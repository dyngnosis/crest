#include "msgpack.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static mp_value_t *mp_alloc(mp_type_t type) {
    mp_value_t *v = calloc(1, sizeof(mp_value_t));
    if (v) v->type = type;
    return v;
}

void mp_free(mp_value_t *v) {
    if (!v) return;
    switch (v->type) {
        case MP_STR:
        case MP_BIN:
            free(v->v.str.data);
            break;
        case MP_ARRAY:
            for (uint32_t i = 0; i < v->v.array.count; i++)
                mp_free(v->v.array.items[i]);
            free(v->v.array.items);
            break;
        case MP_MAP:
            for (uint32_t i = 0; i < v->v.map.count; i++) {
                mp_free(v->v.map.pairs[i].key);
                mp_free(v->v.map.pairs[i].val);
            }
            free(v->v.map.pairs);
            break;
        case MP_EXT:
            free(v->v.ext.data);
            break;
        default:
            break;
    }
    free(v);
}

int mp_parse(stream_t *s, mp_value_t **out) {
    uint8_t b;
    if (stream_read_u8(s, &b) != 0) return -1;

    mp_value_t *v = NULL;

    /* positive fixint: 0xxxxxxx */
    if ((b & 0x80) == 0x00) {
        v = mp_alloc(MP_UINT);
        if (!v) return -1;
        v->v.u64 = b;
        *out = v;
        return 0;
    }
    /* fixmap: 1000xxxx */
    if ((b & 0xF0) == 0x80) {
        uint32_t n = b & 0x0F;
        v = mp_alloc(MP_MAP);
        if (!v) return -1;
        v->v.map.count = n;
        if (n > 0) {
            v->v.map.pairs = calloc(n, sizeof(mp_kv_t));
            if (!v->v.map.pairs) { free(v); return -1; }
            for (uint32_t i = 0; i < n; i++) {
                if (mp_parse(s, &v->v.map.pairs[i].key) != 0) { mp_free(v); return -1; }
                if (mp_parse(s, &v->v.map.pairs[i].val) != 0) { mp_free(v); return -1; }
            }
        }
        *out = v;
        return 0;
    }
    /* fixarray: 1001xxxx */
    if ((b & 0xF0) == 0x90) {
        uint32_t n = b & 0x0F;
        v = mp_alloc(MP_ARRAY);
        if (!v) return -1;
        v->v.array.count = n;
        if (n > 0) {
            v->v.array.items = calloc(n, sizeof(mp_value_t *));
            if (!v->v.array.items) { free(v); return -1; }
            for (uint32_t i = 0; i < n; i++) {
                if (mp_parse(s, &v->v.array.items[i]) != 0) { mp_free(v); return -1; }
            }
        }
        *out = v;
        return 0;
    }
    /* fixstr: 101xxxxx */
    if ((b & 0xE0) == 0xA0) {
        uint32_t n = b & 0x1F;
        v = mp_alloc(MP_STR);
        if (!v) return -1;
        v->v.str.len = n;
        v->v.str.data = malloc(n + 1);
        if (!v->v.str.data) { free(v); return -1; }
        if (stream_read_bytes(s, v->v.str.data, n) != 0) { mp_free(v); return -1; }
        v->v.str.data[n] = '\0';
        *out = v;
        return 0;
    }
    /* negative fixint: 111xxxxx */
    if ((b & 0xE0) == 0xE0) {
        v = mp_alloc(MP_INT);
        if (!v) return -1;
        v->v.i64 = (int8_t)b;
        *out = v;
        return 0;
    }

    switch (b) {
        case 0xC0: /* nil */
            v = mp_alloc(MP_NIL);
            if (!v) return -1;
            *out = v;
            return 0;
        case 0xC2: /* false */
            v = mp_alloc(MP_BOOL);
            if (!v) return -1;
            v->v.boolean = 0;
            *out = v;
            return 0;
        case 0xC3: /* true */
            v = mp_alloc(MP_BOOL);
            if (!v) return -1;
            v->v.boolean = 1;
            *out = v;
            return 0;
        case 0xC4: case 0xC5: case 0xC6: { /* bin 8/16/32 */
            uint32_t n = 0;
            if (b == 0xC4) { uint8_t t; if (stream_read_u8(s, &t) != 0) return -1; n = t; }
            else if (b == 0xC5) { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; n = t; }
            else { if (stream_read_u32_be(s, &n) != 0) return -1; }
            v = mp_alloc(MP_BIN);
            if (!v) return -1;
            v->v.str.len = n;
            v->v.str.data = malloc(n + 1);
            if (!v->v.str.data) { free(v); return -1; }
            if (stream_read_bytes(s, v->v.str.data, n) != 0) { mp_free(v); return -1; }
            v->v.str.data[n] = '\0';
            *out = v;
            return 0;
        }
        case 0xC7: case 0xC8: case 0xC9: { /* ext 8/16/32 */
            uint32_t n = 0;
            if (b == 0xC7) { uint8_t t; if (stream_read_u8(s, &t) != 0) return -1; n = t; }
            else if (b == 0xC8) { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; n = t; }
            else { if (stream_read_u32_be(s, &n) != 0) return -1; }
            uint8_t type_byte;
            if (stream_read_u8(s, &type_byte) != 0) return -1;
            v = mp_alloc(MP_EXT);
            if (!v) return -1;
            v->v.ext.type_code = (int8_t)type_byte;
            v->v.ext.len = n;
            v->v.ext.data = malloc(n + 1);
            if (!v->v.ext.data) { free(v); return -1; }
            if (stream_read_bytes(s, v->v.ext.data, n) != 0) { mp_free(v); return -1; }
            v->v.ext.data[n] = '\0';
            *out = v;
            return 0;
        }
        case 0xCA: { /* float32 */
            uint32_t bits;
            if (stream_read_u32_be(s, &bits) != 0) return -1;
            v = mp_alloc(MP_FLOAT32);
            if (!v) return -1;
            memcpy(&v->v.f32, &bits, 4);
            *out = v;
            return 0;
        }
        case 0xCB: { /* float64 */
            uint64_t bits;
            if (stream_read_u64_be(s, &bits) != 0) return -1;
            v = mp_alloc(MP_FLOAT64);
            if (!v) return -1;
            memcpy(&v->v.f64, &bits, 8);
            *out = v;
            return 0;
        }
        case 0xCC: { uint8_t t;  if (stream_read_u8(s, &t) != 0) return -1; v = mp_alloc(MP_UINT); if (!v) return -1; v->v.u64 = t; *out = v; return 0; }
        case 0xCD: { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; v = mp_alloc(MP_UINT); if (!v) return -1; v->v.u64 = t; *out = v; return 0; }
        case 0xCE: { uint32_t t; if (stream_read_u32_be(s, &t) != 0) return -1; v = mp_alloc(MP_UINT); if (!v) return -1; v->v.u64 = t; *out = v; return 0; }
        case 0xCF: { uint64_t t; if (stream_read_u64_be(s, &t) != 0) return -1; v = mp_alloc(MP_UINT); if (!v) return -1; v->v.u64 = t; *out = v; return 0; }
        case 0xD0: { uint8_t t;  if (stream_read_u8(s, &t) != 0) return -1; v = mp_alloc(MP_INT); if (!v) return -1; v->v.i64 = (int8_t)t; *out = v; return 0; }
        case 0xD1: { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; v = mp_alloc(MP_INT); if (!v) return -1; v->v.i64 = (int16_t)t; *out = v; return 0; }
        case 0xD2: { uint32_t t; if (stream_read_u32_be(s, &t) != 0) return -1; v = mp_alloc(MP_INT); if (!v) return -1; v->v.i64 = (int32_t)t; *out = v; return 0; }
        case 0xD3: { uint64_t t; if (stream_read_u64_be(s, &t) != 0) return -1; v = mp_alloc(MP_INT); if (!v) return -1; v->v.i64 = (int64_t)t; *out = v; return 0; }
        case 0xD4: case 0xD5: case 0xD6: case 0xD7: case 0xD8: { /* fixext 1/2/4/8/16 */
            uint32_t sizes[] = {1, 2, 4, 8, 16};
            uint32_t n = sizes[b - 0xD4];
            uint8_t type_byte;
            if (stream_read_u8(s, &type_byte) != 0) return -1;
            v = mp_alloc(MP_EXT);
            if (!v) return -1;
            v->v.ext.type_code = (int8_t)type_byte;
            v->v.ext.len = n;
            v->v.ext.data = malloc(n + 1);
            if (!v->v.ext.data) { free(v); return -1; }
            if (stream_read_bytes(s, v->v.ext.data, n) != 0) { mp_free(v); return -1; }
            v->v.ext.data[n] = '\0';
            *out = v;
            return 0;
        }
        case 0xD9: case 0xDA: case 0xDB: { /* str 8/16/32 */
            uint32_t n = 0;
            if (b == 0xD9) { uint8_t t; if (stream_read_u8(s, &t) != 0) return -1; n = t; }
            else if (b == 0xDA) { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; n = t; }
            else { if (stream_read_u32_be(s, &n) != 0) return -1; }
            v = mp_alloc(MP_STR);
            if (!v) return -1;
            v->v.str.len = n;
            v->v.str.data = malloc(n + 1);
            if (!v->v.str.data) { free(v); return -1; }
            if (stream_read_bytes(s, v->v.str.data, n) != 0) { mp_free(v); return -1; }
            v->v.str.data[n] = '\0';
            *out = v;
            return 0;
        }
        case 0xDC: case 0xDD: { /* array 16/32 */
            uint32_t n = 0;
            if (b == 0xDC) { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; n = t; }
            else { if (stream_read_u32_be(s, &n) != 0) return -1; }
            v = mp_alloc(MP_ARRAY);
            if (!v) return -1;
            v->v.array.count = n;
            if (n > 0) {
                v->v.array.items = calloc(n, sizeof(mp_value_t *));
                if (!v->v.array.items) { free(v); return -1; }
                for (uint32_t i = 0; i < n; i++) {
                    if (mp_parse(s, &v->v.array.items[i]) != 0) { mp_free(v); return -1; }
                }
            }
            *out = v;
            return 0;
        }
        case 0xDE: case 0xDF: { /* map 16/32 */
            uint32_t n = 0;
            if (b == 0xDE) { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; n = t; }
            else { if (stream_read_u32_be(s, &n) != 0) return -1; }
            v = mp_alloc(MP_MAP);
            if (!v) return -1;
            v->v.map.count = n;
            if (n > 0) {
                v->v.map.pairs = calloc(n, sizeof(mp_kv_t));
                if (!v->v.map.pairs) { free(v); return -1; }
                for (uint32_t i = 0; i < n; i++) {
                    if (mp_parse(s, &v->v.map.pairs[i].key) != 0) { mp_free(v); return -1; }
                    if (mp_parse(s, &v->v.map.pairs[i].val) != 0) { mp_free(v); return -1; }
                }
            }
            *out = v;
            return 0;
        }
        default:
            return -1;
    }
}

int mp_parse_buf(const uint8_t *data, size_t len, mp_value_t **out) {
    stream_t s;
    stream_init(&s, data, len);
    return mp_parse(&s, out);
}

/* ---- Encoder ---- */
static int buf_push(uint8_t **buf, size_t *len, size_t *cap, const uint8_t *data, size_t n) {
    while (*len + n > *cap) {
        size_t new_cap = (*cap == 0) ? 64 : *cap * 2;
        uint8_t *nb = realloc(*buf, new_cap);
        if (!nb) return -1;
        *buf = nb;
        *cap = new_cap;
    }
    memcpy(*buf + *len, data, n);
    *len += n;
    return 0;
}

static int buf_push_u8(uint8_t **buf, size_t *len, size_t *cap, uint8_t v) {
    return buf_push(buf, len, cap, &v, 1);
}

int mp_encode(const mp_value_t *v, uint8_t **buf, size_t *len, size_t *cap) {
    if (!v) return -1;
    uint8_t tmp[16];
    switch (v->type) {
        case MP_NIL:
            return buf_push_u8(buf, len, cap, 0xC0);
        case MP_BOOL:
            return buf_push_u8(buf, len, cap, v->v.boolean ? 0xC3 : 0xC2);
        case MP_UINT: {
            uint64_t u = v->v.u64;
            if (u <= 0x7F) { tmp[0] = (uint8_t)u; return buf_push(buf, len, cap, tmp, 1); }
            if (u <= 0xFF) { tmp[0] = 0xCC; tmp[1] = (uint8_t)u; return buf_push(buf, len, cap, tmp, 2); }
            if (u <= 0xFFFF) { tmp[0] = 0xCD; write_u16_be(tmp+1, (uint16_t)u); return buf_push(buf, len, cap, tmp, 3); }
            if (u <= 0xFFFFFFFFULL) { tmp[0] = 0xCE; write_u32_be(tmp+1, (uint32_t)u); return buf_push(buf, len, cap, tmp, 5); }
            tmp[0] = 0xCF; write_u64_be(tmp+1, u); return buf_push(buf, len, cap, tmp, 9);
        }
        case MP_INT: {
            int64_t i = v->v.i64;
            if (i >= -32 && i <= 127) { tmp[0] = (uint8_t)(int8_t)i; return buf_push(buf, len, cap, tmp, 1); }
            if (i >= -128 && i <= 127) { tmp[0] = 0xD0; tmp[1] = (uint8_t)(int8_t)i; return buf_push(buf, len, cap, tmp, 2); }
            if (i >= -32768 && i <= 32767) { tmp[0] = 0xD1; write_u16_be(tmp+1, (uint16_t)(int16_t)i); return buf_push(buf, len, cap, tmp, 3); }
            if (i >= -2147483648LL && i <= 2147483647LL) { tmp[0] = 0xD2; write_u32_be(tmp+1, (uint32_t)(int32_t)i); return buf_push(buf, len, cap, tmp, 5); }
            tmp[0] = 0xD3; write_u64_be(tmp+1, (uint64_t)i); return buf_push(buf, len, cap, tmp, 9);
        }
        case MP_FLOAT32: {
            uint32_t bits; memcpy(&bits, &v->v.f32, 4);
            tmp[0] = 0xCA; write_u32_be(tmp+1, bits); return buf_push(buf, len, cap, tmp, 5);
        }
        case MP_FLOAT64: {
            uint64_t bits; memcpy(&bits, &v->v.f64, 8);
            tmp[0] = 0xCB; write_u64_be(tmp+1, bits); return buf_push(buf, len, cap, tmp, 9);
        }
        case MP_STR: {
            uint32_t n = v->v.str.len;
            if (n <= 31) { tmp[0] = 0xA0 | (uint8_t)n; buf_push(buf, len, cap, tmp, 1); }
            else if (n <= 0xFF) { tmp[0] = 0xD9; tmp[1] = (uint8_t)n; buf_push(buf, len, cap, tmp, 2); }
            else if (n <= 0xFFFF) { tmp[0] = 0xDA; write_u16_be(tmp+1, (uint16_t)n); buf_push(buf, len, cap, tmp, 3); }
            else { tmp[0] = 0xDB; write_u32_be(tmp+1, n); buf_push(buf, len, cap, tmp, 5); }
            return buf_push(buf, len, cap, v->v.str.data, n);
        }
        case MP_BIN: {
            uint32_t n = v->v.str.len;
            if (n <= 0xFF) { tmp[0] = 0xC4; tmp[1] = (uint8_t)n; buf_push(buf, len, cap, tmp, 2); }
            else if (n <= 0xFFFF) { tmp[0] = 0xC5; write_u16_be(tmp+1, (uint16_t)n); buf_push(buf, len, cap, tmp, 3); }
            else { tmp[0] = 0xC6; write_u32_be(tmp+1, n); buf_push(buf, len, cap, tmp, 5); }
            return buf_push(buf, len, cap, v->v.str.data, n);
        }
        case MP_ARRAY: {
            uint32_t n = v->v.array.count;
            if (n <= 15) { tmp[0] = 0x90 | (uint8_t)n; buf_push(buf, len, cap, tmp, 1); }
            else if (n <= 0xFFFF) { tmp[0] = 0xDC; write_u16_be(tmp+1, (uint16_t)n); buf_push(buf, len, cap, tmp, 3); }
            else { tmp[0] = 0xDD; write_u32_be(tmp+1, n); buf_push(buf, len, cap, tmp, 5); }
            for (uint32_t i = 0; i < n; i++)
                if (mp_encode(v->v.array.items[i], buf, len, cap) != 0) return -1;
            return 0;
        }
        case MP_MAP: {
            uint32_t n = v->v.map.count;
            if (n <= 15) { tmp[0] = 0x80 | (uint8_t)n; buf_push(buf, len, cap, tmp, 1); }
            else if (n <= 0xFFFF) { tmp[0] = 0xDE; write_u16_be(tmp+1, (uint16_t)n); buf_push(buf, len, cap, tmp, 3); }
            else { tmp[0] = 0xDF; write_u32_be(tmp+1, n); buf_push(buf, len, cap, tmp, 5); }
            for (uint32_t i = 0; i < n; i++) {
                if (mp_encode(v->v.map.pairs[i].key, buf, len, cap) != 0) return -1;
                if (mp_encode(v->v.map.pairs[i].val, buf, len, cap) != 0) return -1;
            }
            return 0;
        }
        case MP_EXT: {
            uint32_t n = v->v.ext.len;
            switch (n) {
                case 1:  tmp[0] = 0xD4; break;
                case 2:  tmp[0] = 0xD5; break;
                case 4:  tmp[0] = 0xD6; break;
                case 8:  tmp[0] = 0xD7; break;
                case 16: tmp[0] = 0xD8; break;
                default:
                    if (n <= 0xFF) { tmp[0] = 0xC7; tmp[1] = (uint8_t)n; tmp[2] = (uint8_t)v->v.ext.type_code; buf_push(buf, len, cap, tmp, 3); }
                    else if (n <= 0xFFFF) { tmp[0] = 0xC8; write_u16_be(tmp+1, (uint16_t)n); tmp[3] = (uint8_t)v->v.ext.type_code; buf_push(buf, len, cap, tmp, 4); }
                    else { tmp[0] = 0xC9; write_u32_be(tmp+1, n); tmp[5] = (uint8_t)v->v.ext.type_code; buf_push(buf, len, cap, tmp, 6); }
                    return buf_push(buf, len, cap, v->v.ext.data, n);
            }
            tmp[1] = (uint8_t)v->v.ext.type_code;
            buf_push(buf, len, cap, tmp, 2);
            return buf_push(buf, len, cap, v->v.ext.data, n);
        }
    }
    return -1;
}

/* ---- JSON renderer ---- */
static void mp_to_json_r(const mp_value_t *v, int indent, int depth, char **out, size_t *out_len, size_t *out_cap);

static void json_append(char **out, size_t *len, size_t *cap, const char *s, size_t n) {
    while (*len + n + 1 > *cap) {
        size_t new_cap = (*cap == 0) ? 256 : *cap * 2;
        char *nb = realloc(*out, new_cap);
        if (!nb) return;
        *out = nb; *cap = new_cap;
    }
    memcpy(*out + *len, s, n);
    *len += n;
    (*out)[*len] = '\0';
}

static void json_append_str(char **out, size_t *len, size_t *cap, const char *s) {
    json_append(out, len, cap, s, strlen(s));
}

static void json_indent(char **out, size_t *len, size_t *cap, int indent, int depth) {
    if (indent <= 0) return;
    json_append_str(out, len, cap, "\n");
    for (int i = 0; i < depth * indent; i++)
        json_append_str(out, len, cap, " ");
}

static void mp_to_json_r(const mp_value_t *v, int indent, int depth, char **out, size_t *out_len, size_t *out_cap) {
    if (!v) { json_append_str(out, out_len, out_cap, "null"); return; }
    char tmp[64];
    switch (v->type) {
        case MP_NIL:
            json_append_str(out, out_len, out_cap, "null");
            break;
        case MP_BOOL:
            json_append_str(out, out_len, out_cap, v->v.boolean ? "true" : "false");
            break;
        case MP_UINT:
            snprintf(tmp, sizeof(tmp), "%llu", (unsigned long long)v->v.u64);
            json_append_str(out, out_len, out_cap, tmp);
            break;
        case MP_INT:
            snprintf(tmp, sizeof(tmp), "%lld", (long long)v->v.i64);
            json_append_str(out, out_len, out_cap, tmp);
            break;
        case MP_FLOAT32:
            if (isnan(v->v.f32) || isinf(v->v.f32))
                json_append_str(out, out_len, out_cap, "null");
            else {
                snprintf(tmp, sizeof(tmp), "%g", (double)v->v.f32);
                json_append_str(out, out_len, out_cap, tmp);
            }
            break;
        case MP_FLOAT64:
            if (isnan(v->v.f64) || isinf(v->v.f64))
                json_append_str(out, out_len, out_cap, "null");
            else {
                snprintf(tmp, sizeof(tmp), "%.17g", v->v.f64);
                json_append_str(out, out_len, out_cap, tmp);
            }
            break;
        case MP_STR: {
            size_t esc_max = v->v.str.len * 6 + 4;
            char *esc = malloc(esc_max);
            if (esc) {
                json_escape_string((char *)v->v.str.data, v->v.str.len, esc, esc_max);
                json_append_str(out, out_len, out_cap, esc);
                free(esc);
            }
            break;
        }
        case MP_BIN: {
            /* encode as hex string */
            size_t hexlen = v->v.str.len * 2 + 4;
            char *hex = malloc(hexlen);
            if (hex) {
                hex[0] = '"';
                hex_encode(v->v.str.data, v->v.str.len, hex + 1);
                size_t hlen = strlen(hex);
                hex[hlen] = '"'; hex[hlen+1] = '\0';
                json_append_str(out, out_len, out_cap, hex);
                free(hex);
            }
            break;
        }
        case MP_ARRAY:
            json_append_str(out, out_len, out_cap, "[");
            for (uint32_t i = 0; i < v->v.array.count; i++) {
                if (i > 0) json_append_str(out, out_len, out_cap, ",");
                if (indent > 0) json_indent(out, out_len, out_cap, indent, depth + 1);
                mp_to_json_r(v->v.array.items[i], indent, depth + 1, out, out_len, out_cap);
            }
            if (indent > 0 && v->v.array.count > 0)
                json_indent(out, out_len, out_cap, indent, depth);
            json_append_str(out, out_len, out_cap, "]");
            break;
        case MP_MAP:
            json_append_str(out, out_len, out_cap, "{");
            for (uint32_t i = 0; i < v->v.map.count; i++) {
                if (i > 0) json_append_str(out, out_len, out_cap, ",");
                if (indent > 0) json_indent(out, out_len, out_cap, indent, depth + 1);
                mp_to_json_r(v->v.map.pairs[i].key, indent, depth + 1, out, out_len, out_cap);
                json_append_str(out, out_len, out_cap, ":");
                if (indent > 0) json_append_str(out, out_len, out_cap, " ");
                mp_to_json_r(v->v.map.pairs[i].val, indent, depth + 1, out, out_len, out_cap);
            }
            if (indent > 0 && v->v.map.count > 0)
                json_indent(out, out_len, out_cap, indent, depth);
            json_append_str(out, out_len, out_cap, "}");
            break;
        case MP_EXT: {
            snprintf(tmp, sizeof(tmp), "{\"__ext_type\":%d,\"data\":\"", v->v.ext.type_code);
            json_append_str(out, out_len, out_cap, tmp);
            size_t hexlen = v->v.ext.len * 2 + 2;
            char *hex = malloc(hexlen);
            if (hex) { hex_encode(v->v.ext.data, v->v.ext.len, hex); json_append_str(out, out_len, out_cap, hex); free(hex); }
            json_append_str(out, out_len, out_cap, "\"}");
            break;
        }
    }
}

char *mp_to_json(const mp_value_t *v, int indent) {
    char *out = NULL;
    size_t out_len = 0, out_cap = 0;
    mp_to_json_r(v, indent, 0, &out, &out_len, &out_cap);
    return out;
}
