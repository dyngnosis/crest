#include "cbor.h"
#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

/* CBOR major types */
#define MT_UINT     0
#define MT_NINT     1
#define MT_BSTR     2
#define MT_TSTR     3
#define MT_ARRAY    4
#define MT_MAP      5
#define MT_TAG      6
#define MT_SIMPLE   7

#define CBOR_BREAK  0xFF

static int cbor_decode_r(const uint8_t *data, size_t len, size_t *pos, Value **out, int depth);

static int read_additional(const uint8_t *data, size_t len, size_t *pos,
                           uint8_t additional, uint64_t *val, int *indefinite) {
    *indefinite = 0;
    if (additional < 24) {
        *val = additional;
        return 0;
    }
    switch (additional) {
        case 24:
            if (*pos + 1 > len) return -1;
            *val = data[(*pos)++];
            return 0;
        case 25:
            if (*pos + 2 > len) return -1;
            *val = read_u16_be(data + *pos); *pos += 2;
            return 0;
        case 26:
            if (*pos + 4 > len) return -1;
            *val = read_u32_be(data + *pos); *pos += 4;
            return 0;
        case 27:
            if (*pos + 8 > len) return -1;
            *val = read_u64_be(data + *pos); *pos += 8;
            return 0;
        case 31:
            *indefinite = 1;
            *val = 0;
            return 0;
        default:
            return -1;
    }
}

static int cbor_decode_r(const uint8_t *data, size_t len, size_t *pos, Value **out, int depth) {
    if (depth > 256) return -1;
    if (*pos >= len) return -1;

    uint8_t initial = data[(*pos)++];
    uint8_t major   = initial >> 5;
    uint8_t add     = initial & 0x1F;

    uint64_t argument = 0;
    int indefinite = 0;

    if (initial == CBOR_BREAK) return -1; /* break outside indefinite */

    if (major != MT_SIMPLE || add != 31) {
        /* For most types, read the argument (except for simple break) */
    }

    switch (major) {
        case MT_UINT: {
            if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) return -1;
            *out = value_new_uint(argument);
            return *out ? 0 : -1;
        }
        case MT_NINT: {
            if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) return -1;
            /* Value is -1 - argument */
            if (argument > (uint64_t)INT64_MAX) {
                /* Clamp to INT64_MIN for very large negative numbers */
                *out = value_new_int(INT64_MIN);
            } else {
                *out = value_new_int(-(int64_t)argument - 1);
            }
            return *out ? 0 : -1;
        }
        case MT_BSTR: {
            if (add == 31) {
                /* Indefinite-length byte string: concatenate chunks */
                uint8_t *accum = NULL;
                size_t   accum_len = 0;
                while (*pos < len && data[*pos] != CBOR_BREAK) {
                    uint8_t hdr = data[(*pos)++];
                    if ((hdr >> 5) != MT_BSTR) { free(accum); return -1; }
                    uint8_t chunk_add = hdr & 0x1F;
                    uint64_t chunk_len = 0; int ci = 0;
                    if (read_additional(data, len, pos, chunk_add, &chunk_len, &ci) != 0) { free(accum); return -1; }
                    if (*pos + chunk_len > len) { free(accum); return -1; }
                    uint8_t *tmp = realloc(accum, accum_len + chunk_len);
                    if (!tmp) { free(accum); return -1; }
                    accum = tmp;
                    memcpy(accum + accum_len, data + *pos, chunk_len);
                    accum_len += chunk_len; *pos += chunk_len;
                }
                if (*pos < len) (*pos)++; /* consume break */
                *out = value_new_bytes(accum, accum_len);
                free(accum);
                return *out ? 0 : -1;
            }
            if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) return -1;
            if (len - *pos < 8) return -1;
            *out = value_new_bytes(data + *pos, (size_t)argument);
            *pos += (size_t)argument;
            return *out ? 0 : -1;
        }
        case MT_TSTR: {
            if (add == 31) {
                char *accum = NULL;
                size_t accum_len = 0;
                while (*pos < len && data[*pos] != CBOR_BREAK) {
                    uint8_t hdr = data[(*pos)++];
                    if ((hdr >> 5) != MT_TSTR) { free(accum); return -1; }
                    uint8_t chunk_add = hdr & 0x1F;
                    uint64_t chunk_len = 0; int ci = 0;
                    if (read_additional(data, len, pos, chunk_add, &chunk_len, &ci) != 0) { free(accum); return -1; }
                    if (*pos + chunk_len > len) { free(accum); return -1; }
                    char *tmp = realloc(accum, accum_len + chunk_len + 1);
                    if (!tmp) { free(accum); return -1; }
                    accum = tmp;
                    memcpy(accum + accum_len, data + *pos, chunk_len);
                    accum_len += chunk_len; *pos += chunk_len;
                }
                if (*pos < len) (*pos)++;
                if (!accum) { accum = malloc(1); if (accum) accum[0] = '\0'; accum_len = 0; }
                else { accum[accum_len] = '\0'; }
                *out = value_new_string(accum, accum_len);
                free(accum);
                return *out ? 0 : -1;
            }
            if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) return -1;
            if (len - *pos < 8) return -1;
            *out = value_new_string((const char *)(data + *pos), (size_t)argument);
            *pos += (size_t)argument;
            return *out ? 0 : -1;
        }
        case MT_ARRAY: {
            Value *arr = value_new_array();
            if (!arr) return -1;
            if (add == 31) {
                while (*pos < len && data[*pos] != CBOR_BREAK) {
                    Value *item = NULL;
                    if (cbor_decode_r(data, len, pos, &item, depth + 1) != 0) {
                        value_free(arr); return -1;
                    }
                    value_array_push(arr, item);
                }
                if (*pos < len) (*pos)++;
            } else {
                if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) { value_free(arr); return -1; }
                for (uint64_t i = 0; i < argument; i++) {
                    Value *item = NULL;
                    if (cbor_decode_r(data, len, pos, &item, depth + 1) != 0) {
                        value_free(arr); return -1;
                    }
                    value_array_push(arr, item);
                }
            }
            *out = arr;
            return 0;
        }
        case MT_MAP: {
            Value *map = value_new_map();
            if (!map) return -1;
            if (add == 31) {
                while (*pos < len && data[*pos] != CBOR_BREAK) {
                    Value *key = NULL, *val = NULL;
                    if (cbor_decode_r(data, len, pos, &key, depth + 1) != 0) { value_free(map); return -1; }
                    if (cbor_decode_r(data, len, pos, &val, depth + 1) != 0) { value_free(key); value_free(map); return -1; }
                    /* Convert key to string for our map representation */
                    char keybuf[64];
                    const char *kstr = NULL;
                    char *kfree = NULL;
                    if (key->type == VAL_STRING) {
                        kstr = key->as.string;
                    } else if (key->type == VAL_INT) {
                        snprintf(keybuf, sizeof(keybuf), "%lld", (long long)key->as.integer);
                        kstr = keybuf;
                    } else if (key->type == VAL_UINT) {
                        snprintf(keybuf, sizeof(keybuf), "%llu", (unsigned long long)key->as.uinteger);
                        kstr = keybuf;
                    } else {
                        kstr = "__key__";
                    }
                    (void)kfree;
                    value_map_set(map, kstr, val);
                    value_free(key);
                }
                if (*pos < len) (*pos)++;
            } else {
                if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) { value_free(map); return -1; }
                for (uint64_t i = 0; i < argument; i++) {
                    Value *key = NULL, *val = NULL;
                    if (cbor_decode_r(data, len, pos, &key, depth + 1) != 0) { value_free(map); return -1; }
                    if (cbor_decode_r(data, len, pos, &val, depth + 1) != 0) { value_free(key); value_free(map); return -1; }
                    char keybuf[64];
                    const char *kstr = NULL;
                    if (key->type == VAL_STRING) {
                        kstr = key->as.string;
                    } else if (key->type == VAL_INT) {
                        snprintf(keybuf, sizeof(keybuf), "%lld", (long long)key->as.integer);
                        kstr = keybuf;
                    } else if (key->type == VAL_UINT) {
                        snprintf(keybuf, sizeof(keybuf), "%llu", (unsigned long long)key->as.uinteger);
                        kstr = keybuf;
                    } else {
                        kstr = "__key__";
                    }
                    value_map_set(map, kstr, val);
                    value_free(key);
                }
            }
            *out = map;
            return 0;
        }
        case MT_TAG: {
            /* Skip tag value, decode the tagged item */
            if (read_additional(data, len, pos, add, &argument, &indefinite) != 0) return -1;
            return cbor_decode_r(data, len, pos, out, depth + 1);
        }
        case MT_SIMPLE: {
            switch (add) {
                case 20: *out = value_new_bool(0); return *out ? 0 : -1;
                case 21: *out = value_new_bool(1); return *out ? 0 : -1;
                case 22: *out = value_new_null();  return *out ? 0 : -1;
                case 23: *out = value_new_null();  return *out ? 0 : -1; /* undefined → null */
                case 25: { /* float16 */
                    if (*pos + 2 > len) return -1;
                    uint16_t bits = read_u16_be(data + *pos); *pos += 2;
                    int exp   = (bits >> 10) & 0x1F;
                    int mant  = bits & 0x3FF;
                    double val;
                    if (exp == 0)       val = ldexp((double)mant, -24);
                    else if (exp == 31) val = (mant == 0) ? INFINITY : NAN;
                    else                val = ldexp((double)(mant + 1024), exp - 25);
                    if (bits & 0x8000) val = -val;
                    *out = value_new_float(val);
                    return *out ? 0 : -1;
                }
                case 26: { /* float32 */
                    if (*pos + 4 > len) return -1;
                    uint32_t bits = read_u32_be(data + *pos); *pos += 4;
                    float f; memcpy(&f, &bits, 4);
                    *out = value_new_float((double)f);
                    return *out ? 0 : -1;
                }
                case 27: { /* float64 */
                    if (*pos + 8 > len) return -1;
                    uint64_t bits = read_u64_be(data + *pos); *pos += 8;
                    double d; memcpy(&d, &bits, 8);
                    *out = value_new_float(d);
                    return *out ? 0 : -1;
                }
                default: {
                    /* simple value */
                    if (add == 24) {
                        if (*pos >= len) return -1;
                        (*pos)++;
                    }
                    *out = value_new_null();
                    return *out ? 0 : -1;
                }
            }
        }
    }
    return -1;
}

int cbor_decode(const uint8_t *data, size_t len, Value **out, size_t *consumed) {
    size_t pos = 0;
    int rc = cbor_decode_r(data, len, &pos, out, 0);
    if (consumed) *consumed = pos;
    return rc;
}

/* ---- Encoder ---- */
static int cbor_buf_push(uint8_t **buf, size_t *len, size_t *cap, const uint8_t *data, size_t n) {
    while (*len + n > *cap) {
        size_t nc = (*cap == 0) ? 64 : *cap * 2;
        uint8_t *nb = realloc(*buf, nc);
        if (!nb) return -1;
        *buf = nb; *cap = nc;
    }
    memcpy(*buf + *len, data, n);
    *len += n;
    return 0;
}

static int cbor_write_head(uint8_t **buf, size_t *len, size_t *cap, uint8_t major, uint64_t argument) {
    uint8_t tmp[9];
    major <<= 5;
    if (argument < 24) {
        tmp[0] = major | (uint8_t)argument;
        return cbor_buf_push(buf, len, cap, tmp, 1);
    } else if (argument <= 0xFF) {
        tmp[0] = major | 24; tmp[1] = (uint8_t)argument;
        return cbor_buf_push(buf, len, cap, tmp, 2);
    } else if (argument <= 0xFFFF) {
        tmp[0] = major | 25; write_u16_be(tmp+1, (uint16_t)argument);
        return cbor_buf_push(buf, len, cap, tmp, 3);
    } else if (argument <= 0xFFFFFFFFULL) {
        tmp[0] = major | 26; write_u32_be(tmp+1, (uint32_t)argument);
        return cbor_buf_push(buf, len, cap, tmp, 5);
    } else {
        tmp[0] = major | 27; write_u64_be(tmp+1, argument);
        return cbor_buf_push(buf, len, cap, tmp, 9);
    }
}

int cbor_encode(const Value *v, uint8_t **buf, size_t *len, size_t *cap) {
    if (!v) return -1;
    switch (v->type) {
        case VAL_NULL: {
            uint8_t b = 0xF6; /* null */
            return cbor_buf_push(buf, len, cap, &b, 1);
        }
        case VAL_BOOL: {
            uint8_t b = v->as.boolean ? 0xF5 : 0xF4;
            return cbor_buf_push(buf, len, cap, &b, 1);
        }
        case VAL_UINT:
            return cbor_write_head(buf, len, cap, MT_UINT, v->as.uinteger);
        case VAL_INT: {
            int64_t i = v->as.integer;
            if (i >= 0) return cbor_write_head(buf, len, cap, MT_UINT, (uint64_t)i);
            return cbor_write_head(buf, len, cap, MT_NINT, (uint64_t)(-i - 1));
        }
        case VAL_FLOAT: {
            double d = v->as.number;
            uint8_t tmp[9];
            tmp[0] = 0xFB; /* float64 */
            uint64_t bits; memcpy(&bits, &d, 8);
            write_u64_be(tmp + 1, bits);
            return cbor_buf_push(buf, len, cap, tmp, 9);
        }
        case VAL_STRING: {
            size_t slen = strlen(v->as.string);
            if (cbor_write_head(buf, len, cap, MT_TSTR, slen) != 0) return -1;
            return cbor_buf_push(buf, len, cap, (const uint8_t *)v->as.string, slen);
        }
        case VAL_BYTES: {
            if (cbor_write_head(buf, len, cap, MT_BSTR, v->as.bytes.len) != 0) return -1;
            return cbor_buf_push(buf, len, cap, v->as.bytes.data, v->as.bytes.len);
        }
        case VAL_ARRAY: {
            if (cbor_write_head(buf, len, cap, MT_ARRAY, (uint64_t)v->as.array.count) != 0) return -1;
            for (int i = 0; i < v->as.array.count; i++)
                if (cbor_encode(v->as.array.items[i], buf, len, cap) != 0) return -1;
            return 0;
        }
        case VAL_MAP: {
            if (cbor_write_head(buf, len, cap, MT_MAP, (uint64_t)v->as.map.count) != 0) return -1;
            for (int i = 0; i < v->as.map.count; i++) {
                size_t klen = strlen(v->as.map.keys[i]);
                if (cbor_write_head(buf, len, cap, MT_TSTR, klen) != 0) return -1;
                if (cbor_buf_push(buf, len, cap, (const uint8_t *)v->as.map.keys[i], klen) != 0) return -1;
                if (cbor_encode(v->as.map.vals[i], buf, len, cap) != 0) return -1;
            }
            return 0;
        }
        case VAL_EXT: {
            /* Encode as CBOR tagged byte string */
            uint8_t tag_head[9];
            tag_head[0] = 0xC0 | 24; /* tag, 1-byte argument */
            tag_head[1] = (uint8_t)(uint8_t)v->as.ext.typecode;
            if (cbor_buf_push(buf, len, cap, tag_head, 2) != 0) return -1;
            if (cbor_write_head(buf, len, cap, MT_BSTR, v->as.ext.len) != 0) return -1;
            return cbor_buf_push(buf, len, cap, v->as.ext.data, v->as.ext.len);
        }
    }
    return -1;
}
