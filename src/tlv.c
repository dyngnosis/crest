#include "tlv.h"
#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static int tlv_parse_one(const uint8_t *data, size_t len, size_t *pos, Value **out, int depth);
static int tlv_parse_sequence(const uint8_t *data, size_t len, Value **out, int depth);

static int tlv_parse_one(const uint8_t *data, size_t len, size_t *pos, Value **out, int depth) {
    if (depth > 64) return -1;
    if (*pos + 8 > len) return -1;

    uint32_t tag    = read_u32_be(data + *pos);     *pos += 4;
    uint32_t vlen   = read_u32_be(data + *pos);     *pos += 4;

    if (*pos + vlen > len) return -1;
    const uint8_t *vdata = data + *pos;
    *pos += vlen;

    int is_container = (tag >= TLV_CONTAINER_MIN && tag <= TLV_CONTAINER_MAX);

    if (is_container) {
        if (tag == TLV_TYPE_SEQUENCE) {
            return tlv_parse_sequence(vdata, vlen, out, depth + 1);
        } else if (tag == TLV_TYPE_RECORD) {
            Value *map = value_new_map();
            if (!map) return -1;
            size_t rpos = 0;
            while (rpos + 8 <= vlen) {
                /* Key TLV */
                uint32_t ktag  = read_u32_be(vdata + rpos); rpos += 4;
                uint32_t klen  = read_u32_be(vdata + rpos); rpos += 4;
                if (rpos + klen > vlen) { value_free(map); return -1; }
                if (ktag != TLV_TYPE_STRING) { value_free(map); return -1; }
                char *key = crest_strndup((const char *)(vdata + rpos), klen);
                rpos += klen;
                if (!key) { value_free(map); return -1; }

                /* Value TLV */
                if (rpos + 8 > vlen) { free(key); value_free(map); return -1; }
                Value *val = NULL;
                if (tlv_parse_one(vdata, vlen, &rpos, &val, depth + 1) != 0) {
                    free(key); value_free(map); return -1;
                }
                value_map_set(map, key, val);
                free(key);
            }
            *out = map;
            return 0;
        } else {
            /* Unknown container: return raw bytes */
            *out = value_new_bytes(vdata, vlen);
            return *out ? 0 : -1;
        }
    }

    switch (tag) {
        case TLV_TYPE_STRING: {
            *out = value_new_string((const char *)vdata, vlen);
            return *out ? 0 : -1;
        }
        case TLV_TYPE_INT32: {
            if (vlen != 4) return -1;
            int32_t i32 = (int32_t)read_u32_be(vdata);
            *out = value_new_int((int64_t)i32);
            return *out ? 0 : -1;
        }
        case TLV_TYPE_INT64: {
            if (vlen != 8) return -1;
            uint64_t raw = read_u64_be(vdata);
            int64_t i64; memcpy(&i64, &raw, 8);
            *out = value_new_int(i64);
            return *out ? 0 : -1;
        }
        case TLV_TYPE_FLOAT64: {
            if (vlen != 8) return -1;
            uint64_t bits = read_u64_be(vdata);
            double d; memcpy(&d, &bits, 8);
            *out = value_new_float(d);
            return *out ? 0 : -1;
        }
        case TLV_TYPE_BOOL: {
            if (vlen != 1) return -1;
            *out = value_new_bool(vdata[0] != 0);
            return *out ? 0 : -1;
        }
        case TLV_TYPE_BYTES: {
            *out = value_new_bytes(vdata, vlen);
            return *out ? 0 : -1;
        }
        default: {
            /* Unknown type: represent as bytes with tag metadata */
            *out = value_new_bytes(vdata, vlen);
            return *out ? 0 : -1;
        }
    }
}

static int tlv_parse_sequence(const uint8_t *data, size_t len, Value **out, int depth) {
    Value *arr = value_new_array();
    if (!arr) return -1;
    size_t pos = 0;
    while (pos + 8 <= len) {
        Value *item = NULL;
        if (tlv_parse_one(data, len, &pos, &item, depth) != 0) {
            value_free(arr); return -1;
        }
        value_array_push(arr, item);
    }
    *out = arr;
    return 0;
}

int tlv_parse(const uint8_t *data, size_t len, Value **out) {
    /* Top-level: treat input as a sequence of TLV items.
       If there's exactly one item, return it directly. */
    size_t pos = 0;
    if (len < 8) return -1;

    /* Peek at how many top-level items there are */
    Value *arr = value_new_array();
    if (!arr) return -1;
    while (pos + 8 <= len) {
        Value *item = NULL;
        if (tlv_parse_one(data, len, &pos, &item, 0) != 0) {
            value_free(arr); return -1;
        }
        value_array_push(arr, item);
    }

    if (arr->as.array.count == 1) {
        /* Unwrap single item */
        Value *single = arr->as.array.items[0];
        arr->as.array.items[0] = value_new_null(); /* prevent double-free */
        value_free(arr);
        *out = single;
    } else {
        *out = arr;
    }
    return 0;
}

/* ---- Encoder ---- */
static int tlv_buf_push(uint8_t **buf, size_t *len, size_t *cap, const uint8_t *data, size_t n) {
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

static int tlv_write_field(uint8_t **buf, size_t *len, size_t *cap,
                           uint32_t tag, const uint8_t *data, uint32_t dlen) {
    uint8_t hdr[8];
    write_u32_be(hdr, tag);
    write_u32_be(hdr + 4, dlen);
    if (tlv_buf_push(buf, len, cap, hdr, 8) != 0) return -1;
    if (dlen > 0 && tlv_buf_push(buf, len, cap, data, dlen) != 0) return -1;
    return 0;
}

int tlv_encode(const Value *v, uint8_t **buf, size_t *len, size_t *cap) {
    if (!v) return -1;
    switch (v->type) {
        case VAL_NULL: {
            /* Encode null as zero-length bytes */
            return tlv_write_field(buf, len, cap, TLV_TYPE_BYTES, NULL, 0);
        }
        case VAL_BOOL: {
            uint8_t b = v->as.boolean ? 0x01 : 0x00;
            return tlv_write_field(buf, len, cap, TLV_TYPE_BOOL, &b, 1);
        }
        case VAL_INT: {
            uint8_t tmp[8];
            int64_t i = v->as.integer;
            if (i >= INT32_MIN && i <= INT32_MAX) {
                write_u32_be(tmp, (uint32_t)(int32_t)i);
                return tlv_write_field(buf, len, cap, TLV_TYPE_INT32, tmp, 4);
            }
            write_u64_be(tmp, (uint64_t)i);
            return tlv_write_field(buf, len, cap, TLV_TYPE_INT64, tmp, 8);
        }
        case VAL_UINT: {
            uint8_t tmp[8];
            uint64_t u = v->as.uinteger;
            if (u <= (uint64_t)INT32_MAX) {
                write_u32_be(tmp, (uint32_t)u);
                return tlv_write_field(buf, len, cap, TLV_TYPE_INT32, tmp, 4);
            }
            write_u64_be(tmp, u);
            return tlv_write_field(buf, len, cap, TLV_TYPE_INT64, tmp, 8);
        }
        case VAL_FLOAT: {
            uint8_t tmp[8];
            double d = v->as.number;
            uint64_t bits; memcpy(&bits, &d, 8);
            write_u64_be(tmp, bits);
            return tlv_write_field(buf, len, cap, TLV_TYPE_FLOAT64, tmp, 8);
        }
        case VAL_STRING: {
            size_t slen = strlen(v->as.string);
            return tlv_write_field(buf, len, cap, TLV_TYPE_STRING,
                                   (const uint8_t *)v->as.string, (uint32_t)slen);
        }
        case VAL_BYTES: {
            return tlv_write_field(buf, len, cap, TLV_TYPE_BYTES,
                                   v->as.bytes.data, (uint32_t)v->as.bytes.len);
        }
        case VAL_ARRAY: {
            /* Build the sequence payload first, then wrap */
            uint8_t *inner = NULL;
            size_t inner_len = 0, inner_cap = 0;
            for (int i = 0; i < v->as.array.count; i++) {
                if (tlv_encode(v->as.array.items[i], &inner, &inner_len, &inner_cap) != 0) {
                    free(inner); return -1;
                }
            }
            uint8_t hdr[8];
            write_u32_be(hdr, TLV_TYPE_SEQUENCE);
            write_u32_be(hdr + 4, (uint32_t)inner_len);
            if (tlv_buf_push(buf, len, cap, hdr, 8) != 0) { free(inner); return -1; }
            if (inner_len > 0 && tlv_buf_push(buf, len, cap, inner, inner_len) != 0) { free(inner); return -1; }
            free(inner);
            return 0;
        }
        case VAL_MAP: {
            /* Build the record payload: key-string TLV + value TLV pairs */
            uint8_t *inner = NULL;
            size_t inner_len = 0, inner_cap = 0;
            for (int i = 0; i < v->as.map.count; i++) {
                const char *key = v->as.map.keys[i];
                size_t klen = strlen(key);
                if (tlv_write_field(&inner, &inner_len, &inner_cap,
                                    TLV_TYPE_STRING, (const uint8_t *)key, (uint32_t)klen) != 0) {
                    free(inner); return -1;
                }
                if (tlv_encode(v->as.map.vals[i], &inner, &inner_len, &inner_cap) != 0) {
                    free(inner); return -1;
                }
            }
            uint8_t hdr[8];
            write_u32_be(hdr, TLV_TYPE_RECORD);
            write_u32_be(hdr + 4, (uint32_t)inner_len);
            if (tlv_buf_push(buf, len, cap, hdr, 8) != 0) { free(inner); return -1; }
            if (inner_len > 0 && tlv_buf_push(buf, len, cap, inner, inner_len) != 0) { free(inner); return -1; }
            free(inner);
            return 0;
        }
        case VAL_EXT: {
            return tlv_write_field(buf, len, cap, TLV_TYPE_BYTES,
                                   v->as.ext.data, (uint32_t)v->as.ext.len);
        }
    }
    return -1;
}
