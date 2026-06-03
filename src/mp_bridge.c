#include "mp_bridge.h"
#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int buf_push(uint8_t **buf, size_t *len, size_t *cap,
                    const uint8_t *data, size_t n) {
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

static int push_u8(uint8_t **buf, size_t *len, size_t *cap, uint8_t v) {
    return buf_push(buf, len, cap, &v, 1);
}

int msgpack_encode_value(const Value *v, uint8_t **buf, size_t *len, size_t *cap) {
    if (!v) return push_u8(buf, len, cap, 0xC0); /* nil */
    uint8_t tmp[16];

    switch (v->type) {
        case VAL_NULL:
            return push_u8(buf, len, cap, 0xC0);

        case VAL_BOOL:
            return push_u8(buf, len, cap, v->as.boolean ? 0xC3 : 0xC2);

        case VAL_INT: {
            int64_t i = v->as.integer;
            if (i >= -32 && i <= 127) {
                tmp[0] = (uint8_t)(int8_t)i;
                return buf_push(buf, len, cap, tmp, 1);
            }
            if (i >= -128 && i <= 127) {
                tmp[0] = 0xD0; tmp[1] = (uint8_t)(int8_t)i;
                return buf_push(buf, len, cap, tmp, 2);
            }
            if (i >= -32768 && i <= 32767) {
                tmp[0] = 0xD1; write_u16_be(tmp+1, (uint16_t)(int16_t)i);
                return buf_push(buf, len, cap, tmp, 3);
            }
            if (i >= -2147483648LL && i <= 2147483647LL) {
                tmp[0] = 0xD2; write_u32_be(tmp+1, (uint32_t)(int32_t)i);
                return buf_push(buf, len, cap, tmp, 5);
            }
            tmp[0] = 0xD3; write_u64_be(tmp+1, (uint64_t)i);
            return buf_push(buf, len, cap, tmp, 9);
        }

        case VAL_UINT: {
            uint64_t u = v->as.uinteger;
            if (u <= 0x7F) {
                tmp[0] = (uint8_t)u;
                return buf_push(buf, len, cap, tmp, 1);
            }
            if (u <= 0xFF) {
                tmp[0] = 0xCC; tmp[1] = (uint8_t)u;
                return buf_push(buf, len, cap, tmp, 2);
            }
            if (u <= 0xFFFF) {
                tmp[0] = 0xCD; write_u16_be(tmp+1, (uint16_t)u);
                return buf_push(buf, len, cap, tmp, 3);
            }
            if (u <= 0xFFFFFFFFULL) {
                tmp[0] = 0xCE; write_u32_be(tmp+1, (uint32_t)u);
                return buf_push(buf, len, cap, tmp, 5);
            }
            tmp[0] = 0xCF; write_u64_be(tmp+1, u);
            return buf_push(buf, len, cap, tmp, 9);
        }

        case VAL_FLOAT: {
            double d = v->as.number;
            /* Try float32 if it round-trips without loss */
            float f32 = (float)d;
            if ((double)f32 == d && !isnan(d) && !isinf(d)) {
                uint32_t bits; memcpy(&bits, &f32, 4);
                tmp[0] = 0xCA; write_u32_be(tmp+1, bits);
                return buf_push(buf, len, cap, tmp, 5);
            }
            uint64_t bits; memcpy(&bits, &d, 8);
            tmp[0] = 0xCB; write_u64_be(tmp+1, bits);
            return buf_push(buf, len, cap, tmp, 9);
        }

        case VAL_STRING: {
            size_t n = strlen(v->as.string);
            if (n <= 31) {
                tmp[0] = 0xA0 | (uint8_t)n;
                buf_push(buf, len, cap, tmp, 1);
            } else if (n <= 0xFF) {
                tmp[0] = 0xD9; tmp[1] = (uint8_t)n;
                buf_push(buf, len, cap, tmp, 2);
            } else if (n <= 0xFFFF) {
                tmp[0] = 0xDA; write_u16_be(tmp+1, (uint16_t)n);
                buf_push(buf, len, cap, tmp, 3);
            } else {
                tmp[0] = 0xDB; write_u32_be(tmp+1, (uint32_t)n);
                buf_push(buf, len, cap, tmp, 5);
            }
            return buf_push(buf, len, cap, (const uint8_t *)v->as.string, n);
        }

        case VAL_BYTES: {
            size_t n = v->as.bytes.len;
            if (n <= 0xFF) {
                tmp[0] = 0xC4; tmp[1] = (uint8_t)n;
                buf_push(buf, len, cap, tmp, 2);
            } else if (n <= 0xFFFF) {
                tmp[0] = 0xC5; write_u16_be(tmp+1, (uint16_t)n);
                buf_push(buf, len, cap, tmp, 3);
            } else {
                tmp[0] = 0xC6; write_u32_be(tmp+1, (uint32_t)n);
                buf_push(buf, len, cap, tmp, 5);
            }
            return buf_push(buf, len, cap, v->as.bytes.data, n);
        }

        case VAL_ARRAY: {
            uint32_t n = (uint32_t)v->as.array.count;
            if (n <= 15) {
                tmp[0] = 0x90 | (uint8_t)n;
                buf_push(buf, len, cap, tmp, 1);
            } else if (n <= 0xFFFF) {
                tmp[0] = 0xDC; write_u16_be(tmp+1, (uint16_t)n);
                buf_push(buf, len, cap, tmp, 3);
            } else {
                tmp[0] = 0xDD; write_u32_be(tmp+1, n);
                buf_push(buf, len, cap, tmp, 5);
            }
            for (int i = 0; i < v->as.array.count; i++)
                if (msgpack_encode_value(v->as.array.items[i], buf, len, cap) != 0) return -1;
            return 0;
        }

        case VAL_MAP: {
            uint32_t n = (uint32_t)v->as.map.count;
            if (n <= 15) {
                tmp[0] = 0x80 | (uint8_t)n;
                buf_push(buf, len, cap, tmp, 1);
            } else if (n <= 0xFFFF) {
                tmp[0] = 0xDE; write_u16_be(tmp+1, (uint16_t)n);
                buf_push(buf, len, cap, tmp, 3);
            } else {
                tmp[0] = 0xDF; write_u32_be(tmp+1, n);
                buf_push(buf, len, cap, tmp, 5);
            }
            for (int i = 0; i < v->as.map.count; i++) {
                /* Encode key as string */
                const char *key = v->as.map.keys[i];
                size_t klen = strlen(key);
                if (klen <= 31) {
                    tmp[0] = 0xA0 | (uint8_t)klen;
                    buf_push(buf, len, cap, tmp, 1);
                } else if (klen <= 0xFF) {
                    tmp[0] = 0xD9; tmp[1] = (uint8_t)klen;
                    buf_push(buf, len, cap, tmp, 2);
                } else {
                    tmp[0] = 0xDA; write_u16_be(tmp+1, (uint16_t)klen);
                    buf_push(buf, len, cap, tmp, 3);
                }
                buf_push(buf, len, cap, (const uint8_t *)key, klen);
                if (msgpack_encode_value(v->as.map.vals[i], buf, len, cap) != 0) return -1;
            }
            return 0;
        }

        case VAL_EXT: {
            size_t n = v->as.ext.len;
            switch (n) {
                case 1: tmp[0] = 0xD4; break;
                case 2: tmp[0] = 0xD5; break;
                case 4: tmp[0] = 0xD6; break;
                case 8: tmp[0] = 0xD7; break;
                case 16: tmp[0] = 0xD8; break;
                default:
                    if (n <= 0xFF) {
                        tmp[0] = 0xC7; tmp[1] = (uint8_t)n;
                        tmp[2] = (uint8_t)v->as.ext.typecode;
                        buf_push(buf, len, cap, tmp, 3);
                    } else if (n <= 0xFFFF) {
                        tmp[0] = 0xC8; write_u16_be(tmp+1, (uint16_t)n);
                        tmp[3] = (uint8_t)v->as.ext.typecode;
                        buf_push(buf, len, cap, tmp, 4);
                    } else {
                        tmp[0] = 0xC9; write_u32_be(tmp+1, (uint32_t)n);
                        tmp[5] = (uint8_t)v->as.ext.typecode;
                        buf_push(buf, len, cap, tmp, 6);
                    }
                    return buf_push(buf, len, cap, v->as.ext.data, n);
            }
            tmp[1] = (uint8_t)v->as.ext.typecode;
            buf_push(buf, len, cap, tmp, 2);
            return buf_push(buf, len, cap, v->as.ext.data, n);
        }
    }
    return -1;
}
