#include "convert.h"
#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>

/* =========================================================
 * JSON Serializer (value_to_json)
 * ========================================================= */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} JBuf;

static void jbuf_init(JBuf *b) { b->data = NULL; b->len = 0; b->cap = 0; }

static int jbuf_append(JBuf *b, const char *s, size_t n) {
    while (b->len + n + 1 > b->cap) {
        size_t nc = (b->cap == 0) ? 256 : b->cap * 2;
        char *nd = realloc(b->data, nc);
        if (!nd) return -1;
        b->data = nd; b->cap = nc;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

static int jbuf_append_str(JBuf *b, const char *s) {
    return jbuf_append(b, s, strlen(s));
}

static int jbuf_append_char(JBuf *b, char c) {
    return jbuf_append(b, &c, 1);
}

static void jbuf_indent(JBuf *b, int indent, int depth) {
    if (indent <= 0) return;
    jbuf_append_char(b, '\n');
    for (int i = 0; i < depth * indent; i++)
        jbuf_append_char(b, ' ');
}

static void serialize_string(JBuf *b, const char *s) {
    jbuf_append_char(b, '"');
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        switch (c) {
            case '"':  jbuf_append(b, "\\\"", 2); break;
            case '\\': jbuf_append(b, "\\\\", 2); break;
            case '\n': jbuf_append(b, "\\n",  2); break;
            case '\r': jbuf_append(b, "\\r",  2); break;
            case '\t': jbuf_append(b, "\\t",  2); break;
            default:
                if (c < 0x20) {
                    char esc[8];
                    snprintf(esc, sizeof(esc), "\\u%04x", c);
                    jbuf_append_str(b, esc);
                } else {
                    jbuf_append_char(b, (char)c);
                }
                break;
        }
    }
    jbuf_append_char(b, '"');
}

static void value_to_json_r(JBuf *b, const Value *v, int indent, int depth) {
    if (!v) { jbuf_append_str(b, "null"); return; }
    char tmp[64];
    switch (v->type) {
        case VAL_NULL:
            jbuf_append_str(b, "null");
            break;
        case VAL_BOOL:
            jbuf_append_str(b, v->as.boolean ? "true" : "false");
            break;
        case VAL_INT:
            snprintf(tmp, sizeof(tmp), "%lld", (long long)v->as.integer);
            jbuf_append_str(b, tmp);
            break;
        case VAL_UINT:
            snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)v->as.uinteger);
            jbuf_append_str(b, tmp);
            break;
        case VAL_FLOAT:
            if (isnan(v->as.number) || isinf(v->as.number)) {
                jbuf_append_str(b, "null");
            } else {
                snprintf(tmp, sizeof(tmp), "%.17g", v->as.number);
                jbuf_append_str(b, tmp);
            }
            break;
        case VAL_STRING:
            serialize_string(b, v->as.string);
            break;
        case VAL_BYTES: {
            /* Encode binary data as hex string */
            size_t hexlen = v->as.bytes.len * 2 + 3;
            char *hex = malloc(hexlen);
            if (hex) {
                hex[0] = '"';
                hex_encode(v->as.bytes.data, v->as.bytes.len, hex + 1);
                size_t hlen = strlen(hex);
                hex[hlen] = '"'; hex[hlen + 1] = '\0';
                jbuf_append_str(b, hex);
                free(hex);
            } else {
                jbuf_append_str(b, "\"\"");
            }
            break;
        }
        case VAL_ARRAY:
            jbuf_append_char(b, '[');
            for (int i = 0; i < v->as.array.count; i++) {
                if (i > 0) jbuf_append_char(b, ',');
                if (indent > 0) jbuf_indent(b, indent, depth + 1);
                value_to_json_r(b, v->as.array.items[i], indent, depth + 1);
            }
            if (indent > 0 && v->as.array.count > 0)
                jbuf_indent(b, indent, depth);
            jbuf_append_char(b, ']');
            break;
        case VAL_MAP:
            jbuf_append_char(b, '{');
            for (int i = 0; i < v->as.map.count; i++) {
                if (i > 0) jbuf_append_char(b, ',');
                if (indent > 0) jbuf_indent(b, indent, depth + 1);
                serialize_string(b, v->as.map.keys[i]);
                jbuf_append_char(b, ':');
                if (indent > 0) jbuf_append_char(b, ' ');
                value_to_json_r(b, v->as.map.vals[i], indent, depth + 1);
            }
            if (indent > 0 && v->as.map.count > 0)
                jbuf_indent(b, indent, depth);
            jbuf_append_char(b, '}');
            break;
        case VAL_EXT: {
            snprintf(tmp, sizeof(tmp), "{\"__ext_type\":%d,\"data\":\"", v->as.ext.typecode);
            jbuf_append_str(b, tmp);
            size_t hexlen = v->as.ext.len * 2 + 2;
            char *hex = malloc(hexlen);
            if (hex) {
                hex_encode(v->as.ext.data, v->as.ext.len, hex);
                jbuf_append_str(b, hex);
                free(hex);
            }
            jbuf_append_str(b, "\"}");
            break;
        }
    }
}

char *value_to_json(const Value *v, int indent) {
    JBuf b;
    jbuf_init(&b);
    value_to_json_r(&b, v, indent, 0);
    return b.data;
}

/* =========================================================
 * JSON Parser (json_to_value) — recursive descent
 * ========================================================= */

typedef struct {
    const char *src;
    size_t      len;
    size_t      pos;
} JParser;

static void jp_skip_ws(JParser *p) {
    while (p->pos < p->len && isspace((unsigned char)p->src[p->pos]))
        p->pos++;
}

static int jp_peek(JParser *p) {
    jp_skip_ws(p);
    if (p->pos >= p->len) return -1;
    return (unsigned char)p->src[p->pos];
}

static Value *jp_parse_value(JParser *p, int depth);

static Value *jp_parse_string(JParser *p) {
    /* Assumes current char is '"' */
    p->pos++; /* consume opening quote */
    size_t start = p->pos;
    size_t cap = 64;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    size_t blen = 0;

    while (p->pos < p->len && p->src[p->pos] != '"') {
        char c = p->src[p->pos++];
        if (c == '\\') {
            if (p->pos >= p->len) { free(buf); return NULL; }
            char esc = p->src[p->pos++];
            char decoded;
            switch (esc) {
                case '"': decoded = '"'; break;
                case '\\': decoded = '\\'; break;
                case '/': decoded = '/'; break;
                case 'n': decoded = '\n'; break;
                case 'r': decoded = '\r'; break;
                case 't': decoded = '\t'; break;
                case 'b': decoded = '\b'; break;
                case 'f': decoded = '\f'; break;
                case 'u': {
                    if (p->pos + 4 > p->len) { free(buf); return NULL; }
                    char hex[5];
                    memcpy(hex, p->src + p->pos, 4); hex[4] = '\0';
                    p->pos += 4;
                    unsigned int cp = 0;
                    for (int i = 0; i < 4; i++) {
                        cp <<= 4;
                        char hc = hex[i];
                        if (hc >= '0' && hc <= '9') cp |= (unsigned)(hc - '0');
                        else if (hc >= 'a' && hc <= 'f') cp |= (unsigned)(hc - 'a' + 10);
                        else if (hc >= 'A' && hc <= 'F') cp |= (unsigned)(hc - 'A' + 10);
                        else { free(buf); return NULL; }
                    }
                    /* Encode as UTF-8 */
                    if (blen + 4 >= cap) {
                        cap = cap * 2 + 8;
                        char *nb = realloc(buf, cap);
                        if (!nb) { free(buf); return NULL; }
                        buf = nb;
                    }
                    if (cp < 0x80) {
                        buf[blen++] = (char)cp;
                    } else if (cp < 0x800) {
                        buf[blen++] = (char)(0xC0 | (cp >> 6));
                        buf[blen++] = (char)(0x80 | (cp & 0x3F));
                    } else {
                        buf[blen++] = (char)(0xE0 | (cp >> 12));
                        buf[blen++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                        buf[blen++] = (char)(0x80 | (cp & 0x3F));
                    }
                    continue;
                }
                default: decoded = esc; break;
            }
            if (blen + 1 >= cap) {
                cap = cap * 2 + 8;
                char *nb = realloc(buf, cap);
                if (!nb) { free(buf); return NULL; }
                buf = nb;
            }
            buf[blen++] = decoded;
        } else {
            if (blen + 1 >= cap) {
                cap = cap * 2 + 8;
                char *nb = realloc(buf, cap);
                if (!nb) { free(buf); return NULL; }
                buf = nb;
            }
            buf[blen++] = c;
        }
    }
    (void)start;
    if (p->pos < p->len) p->pos++; /* consume closing '"' */
    buf[blen] = '\0';
    Value *v = value_new_string(buf, blen);
    free(buf);
    return v;
}

static Value *jp_parse_number(JParser *p) {
    size_t start = p->pos;
    int is_float = 0;
    int is_neg   = 0;
    if (p->pos < p->len && p->src[p->pos] == '-') {
        is_neg = 1;
        p->pos++;
    }
    while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos]))
        p->pos++;
    if (p->pos < p->len && p->src[p->pos] == '.') {
        is_float = 1; p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos]))
            p->pos++;
    }
    if (p->pos < p->len && (p->src[p->pos] == 'e' || p->src[p->pos] == 'E')) {
        is_float = 1; p->pos++;
        if (p->pos < p->len && (p->src[p->pos] == '+' || p->src[p->pos] == '-'))
            p->pos++;
        while (p->pos < p->len && isdigit((unsigned char)p->src[p->pos]))
            p->pos++;
    }

    char tmp[64];
    size_t nlen = p->pos - start;
    if (nlen >= sizeof(tmp)) return NULL;
    memcpy(tmp, p->src + start, nlen);
    tmp[nlen] = '\0';

    if (is_float) {
        double d = strtod(tmp, NULL);
        return value_new_float(d);
    } else {
        if (is_neg) {
            int64_t i = strtoll(tmp, NULL, 10);
            return value_new_int(i);
        } else {
            uint64_t u = strtoull(tmp, NULL, 10);
            /* Prefer signed int for common values */
            if (u <= (uint64_t)INT64_MAX)
                return value_new_int((int64_t)u);
            return value_new_uint(u);
        }
    }
}

static Value *jp_parse_value(JParser *p, int depth) {
    if (depth > 512) return NULL;
    int c = jp_peek(p);
    if (c < 0) return NULL;

    jp_skip_ws(p);
    c = (int)(unsigned char)p->src[p->pos];

    if (c == '"') return jp_parse_string(p);

    if (c == 'n') {
        if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "null", 4) == 0) {
            p->pos += 4;
            return value_new_null();
        }
        return NULL;
    }
    if (c == 't') {
        if (p->pos + 4 <= p->len && memcmp(p->src + p->pos, "true", 4) == 0) {
            p->pos += 4;
            return value_new_bool(1);
        }
        return NULL;
    }
    if (c == 'f') {
        if (p->pos + 5 <= p->len && memcmp(p->src + p->pos, "false", 5) == 0) {
            p->pos += 5;
            return value_new_bool(0);
        }
        return NULL;
    }
    if (c == '-' || (c >= '0' && c <= '9')) return jp_parse_number(p);

    if (c == '[') {
        p->pos++;
        Value *arr = value_new_array();
        if (!arr) return NULL;
        jp_skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ']') {
            p->pos++;
            return arr;
        }
        while (1) {
            Value *item = jp_parse_value(p, depth + 1);
            if (!item) { value_free(arr); return NULL; }
            value_array_push(arr, item);
            jp_skip_ws(p);
            if (p->pos >= p->len) { value_free(arr); return NULL; }
            char sep = p->src[p->pos++];
            if (sep == ']') break;
            if (sep != ',') { value_free(arr); return NULL; }
        }
        return arr;
    }

    if (c == '{') {
        p->pos++;
        Value *map = value_new_map();
        if (!map) return NULL;
        jp_skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == '}') {
            p->pos++;
            return map;
        }
        while (1) {
            jp_skip_ws(p);
            if (p->pos >= p->len || p->src[p->pos] != '"') { value_free(map); return NULL; }
            Value *kv = jp_parse_string(p);
            if (!kv) { value_free(map); return NULL; }
            const char *key = kv->as.string;

            jp_skip_ws(p);
            if (p->pos >= p->len || p->src[p->pos++] != ':') {
                value_free(kv); value_free(map); return NULL;
            }

            Value *val = jp_parse_value(p, depth + 1);
            if (!val) { value_free(kv); value_free(map); return NULL; }

            value_map_set(map, key, val);
            value_free(kv);

            jp_skip_ws(p);
            if (p->pos >= p->len) { value_free(map); return NULL; }
            char sep = p->src[p->pos++];
            if (sep == '}') break;
            if (sep != ',') { value_free(map); return NULL; }
        }
        return map;
    }

    return NULL;
}

Value *json_to_value(const char *json, size_t len) {
    if (!json) return NULL;
    JParser p;
    p.src = json;
    p.len = len;
    p.pos = 0;
    return jp_parse_value(&p, 0);
}
