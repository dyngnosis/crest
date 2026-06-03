#include "inspect.h"
#include "stream.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* =========================================================
 * Generic annotation builder
 * ========================================================= */

typedef struct {
    char  *data;
    size_t len;
    size_t cap;
    int    count;
} AnnBuf;

static void ann_init(AnnBuf *a) {
    a->data  = NULL;
    a->len   = 0;
    a->cap   = 0;
    a->count = 0;
}

static int ann_append(AnnBuf *a, const char *s, size_t n) {
    while (a->len + n + 1 > a->cap) {
        size_t nc = (a->cap == 0) ? 512 : a->cap * 2;
        char *nd = realloc(a->data, nc);
        if (!nd) return -1;
        a->data = nd; a->cap = nc;
    }
    memcpy(a->data + a->len, s, n);
    a->len += n;
    a->data[a->len] = '\0';
    return 0;
}

static void ann_append_s(AnnBuf *a, const char *s) {
    ann_append(a, s, strlen(s));
}

static void ann_add(AnnBuf *a, size_t offset, size_t end,
                    const char *type, const char *value_json) {
    char tmp[256];
    if (a->count > 0) ann_append_s(a, ",");
    ann_append_s(a, "\n  ");
    snprintf(tmp, sizeof(tmp),
             "{\"offset\":%zu,\"end\":%zu,\"type\":\"%s\",\"value\":",
             offset, end, type);
    ann_append_s(a, tmp);
    ann_append_s(a, value_json ? value_json : "null");
    ann_append_s(a, "}");
    a->count++;
}

/* =========================================================
 * MessagePack Inspector
 * ========================================================= */

static void inspect_mp_r(AnnBuf *a, stream_t *s, int depth);

static void inspect_mp_r(AnnBuf *a, stream_t *s, int depth) {
    if (depth > 64) return;
    size_t start = stream_tell(s);
    uint8_t b;
    if (stream_read_u8(s, &b) != 0) return;

    char vbuf[64];

    /* positive fixint */
    if ((b & 0x80) == 0x00) {
        snprintf(vbuf, sizeof(vbuf), "%u", b);
        ann_add(a, start, stream_tell(s), "fixuint", vbuf);
        return;
    }
    /* negative fixint */
    if ((b & 0xE0) == 0xE0) {
        snprintf(vbuf, sizeof(vbuf), "%d", (int)(int8_t)b);
        ann_add(a, start, stream_tell(s), "fixnint", vbuf);
        return;
    }
    /* fixstr */
    if ((b & 0xE0) == 0xA0) {
        uint32_t n = b & 0x1F;
        if (stream_skip(s, n) != 0) return;
        snprintf(vbuf, sizeof(vbuf), "{\"length\":%u}", n);
        ann_add(a, start, stream_tell(s), "fixstr", vbuf);
        return;
    }
    /* fixmap */
    if ((b & 0xF0) == 0x80) {
        uint32_t n = b & 0x0F;
        snprintf(vbuf, sizeof(vbuf), "{\"count\":%u}", n);
        ann_add(a, start, stream_tell(s), "fixmap", vbuf);
        for (uint32_t i = 0; i < n; i++) {
            inspect_mp_r(a, s, depth + 1); /* key */
            inspect_mp_r(a, s, depth + 1); /* val */
        }
        return;
    }
    /* fixarray */
    if ((b & 0xF0) == 0x90) {
        uint32_t n = b & 0x0F;
        snprintf(vbuf, sizeof(vbuf), "{\"count\":%u}", n);
        ann_add(a, start, stream_tell(s), "fixarray", vbuf);
        for (uint32_t i = 0; i < n; i++)
            inspect_mp_r(a, s, depth + 1);
        return;
    }

    switch (b) {
        case 0xC0: ann_add(a, start, stream_tell(s), "nil", "null"); break;
        case 0xC2: ann_add(a, start, stream_tell(s), "bool", "false"); break;
        case 0xC3: ann_add(a, start, stream_tell(s), "bool", "true"); break;
        case 0xC4: case 0xC5: case 0xC6: {
            uint32_t n = 0;
            if (b == 0xC4) { uint8_t t; stream_read_u8(s, &t); n = t; }
            else if (b == 0xC5) { uint16_t t; stream_read_u16_be(s, &t); n = t; }
            else { stream_read_u32_be(s, &n); }
            stream_skip(s, n);
            snprintf(vbuf, sizeof(vbuf), "{\"length\":%u}", n);
            ann_add(a, start, stream_tell(s), "bin", vbuf);
            break;
        }
        case 0xC7: case 0xC8: case 0xC9: {
            uint32_t n = 0;
            if (b == 0xC7) { uint8_t t; stream_read_u8(s, &t); n = t; }
            else if (b == 0xC8) { uint16_t t; stream_read_u16_be(s, &t); n = t; }
            else { stream_read_u32_be(s, &n); }
            uint8_t tc; stream_read_u8(s, &tc);
            stream_skip(s, n);
            snprintf(vbuf, sizeof(vbuf), "{\"type_code\":%d,\"length\":%u}", (int)(int8_t)tc, n);
            ann_add(a, start, stream_tell(s), "ext", vbuf);
            break;
        }
        case 0xCA: { uint32_t t; stream_read_u32_be(s, &t); float f; memcpy(&f,&t,4); snprintf(vbuf,sizeof(vbuf),"%g",(double)f); ann_add(a, start, stream_tell(s), "float32", vbuf); break; }
        case 0xCB: { uint64_t t; stream_read_u64_be(s, &t); double d; memcpy(&d,&t,8); snprintf(vbuf,sizeof(vbuf),"%.17g",d); ann_add(a, start, stream_tell(s), "float64", vbuf); break; }
        case 0xCC: { uint8_t  t; stream_read_u8(s, &t);  snprintf(vbuf,sizeof(vbuf),"%u",t);  ann_add(a, start, stream_tell(s), "uint8",  vbuf); break; }
        case 0xCD: { uint16_t t; stream_read_u16_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%u",t); ann_add(a, start, stream_tell(s), "uint16", vbuf); break; }
        case 0xCE: { uint32_t t; stream_read_u32_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%u",t); ann_add(a, start, stream_tell(s), "uint32", vbuf); break; }
        case 0xCF: { uint64_t t; stream_read_u64_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%llu",(unsigned long long)t); ann_add(a, start, stream_tell(s), "uint64", vbuf); break; }
        case 0xD0: { uint8_t  t; stream_read_u8(s, &t);  snprintf(vbuf,sizeof(vbuf),"%d",(int)(int8_t)t); ann_add(a, start, stream_tell(s), "int8",  vbuf); break; }
        case 0xD1: { uint16_t t; stream_read_u16_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%d",(int)(int16_t)t); ann_add(a, start, stream_tell(s), "int16", vbuf); break; }
        case 0xD2: { uint32_t t; stream_read_u32_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%d",(int)(int32_t)t); ann_add(a, start, stream_tell(s), "int32", vbuf); break; }
        case 0xD3: { uint64_t t; stream_read_u64_be(s,&t); snprintf(vbuf,sizeof(vbuf),"%lld",(long long)(int64_t)t); ann_add(a, start, stream_tell(s), "int64", vbuf); break; }
        case 0xD4: case 0xD5: case 0xD6: case 0xD7: case 0xD8: {
            uint32_t sizes[] = {1,2,4,8,16};
            uint32_t n = sizes[b - 0xD4];
            uint8_t tc; stream_read_u8(s, &tc);
            stream_skip(s, n);
            snprintf(vbuf, sizeof(vbuf), "{\"type_code\":%d,\"length\":%u}", (int)(int8_t)tc, n);
            ann_add(a, start, stream_tell(s), "fixext", vbuf);
            break;
        }
        case 0xD9: case 0xDA: case 0xDB: {
            uint32_t n = 0;
            if (b == 0xD9) { uint8_t t; stream_read_u8(s, &t); n = t; }
            else if (b == 0xDA) { uint16_t t; stream_read_u16_be(s, &t); n = t; }
            else { stream_read_u32_be(s, &n); }
            stream_skip(s, n);
            snprintf(vbuf, sizeof(vbuf), "{\"length\":%u}", n);
            ann_add(a, start, stream_tell(s), "str", vbuf);
            break;
        }
        case 0xDC: case 0xDD: {
            uint32_t n = 0;
            if (b == 0xDC) { uint16_t t; stream_read_u16_be(s, &t); n = t; }
            else { stream_read_u32_be(s, &n); }
            snprintf(vbuf, sizeof(vbuf), "{\"count\":%u}", n);
            ann_add(a, start, stream_tell(s), "array", vbuf);
            for (uint32_t i = 0; i < n; i++)
                inspect_mp_r(a, s, depth + 1);
            break;
        }
        case 0xDE: case 0xDF: {
            uint32_t n = 0;
            if (b == 0xDE) { uint16_t t; stream_read_u16_be(s, &t); n = t; }
            else { stream_read_u32_be(s, &n); }
            snprintf(vbuf, sizeof(vbuf), "{\"count\":%u}", n);
            ann_add(a, start, stream_tell(s), "map", vbuf);
            for (uint32_t i = 0; i < n; i++) {
                inspect_mp_r(a, s, depth + 1);
                inspect_mp_r(a, s, depth + 1);
            }
            break;
        }
        default:
            snprintf(vbuf, sizeof(vbuf), "\"0x%02x\"", b);
            ann_add(a, start, stream_tell(s), "unknown", vbuf);
            break;
    }
}

char *inspect_msgpack(const uint8_t *data, size_t len) {
    AnnBuf a; ann_init(&a);
    ann_append_s(&a, "[");
    stream_t s; stream_init(&s, data, len);
    while (!stream_eof(&s))
        inspect_mp_r(&a, &s, 0);
    ann_append_s(&a, "\n]");
    return a.data;
}

/* =========================================================
 * CBOR Inspector
 * ========================================================= */

static void inspect_cbor_r(AnnBuf *a, stream_t *s, int depth);

static int cbor_read_head(stream_t *s, uint8_t *major, uint64_t *argument, int *indefinite) {
    uint8_t b;
    if (stream_read_u8(s, &b) != 0) return -1;
    *major = b >> 5;
    uint8_t add = b & 0x1F;
    *indefinite = 0;
    if (add < 24) { *argument = add; return 0; }
    switch (add) {
        case 24: { uint8_t t; if (stream_read_u8(s, &t) != 0) return -1; *argument = t; return 0; }
        case 25: { uint16_t t; if (stream_read_u16_be(s, &t) != 0) return -1; *argument = t; return 0; }
        case 26: { uint32_t t; if (stream_read_u32_be(s, &t) != 0) return -1; *argument = t; return 0; }
        case 27: { uint64_t t; if (stream_read_u64_be(s, &t) != 0) return -1; *argument = t; return 0; }
        case 31: *indefinite = 1; *argument = 0; return 0;
        default: return -1;
    }
}

static void inspect_cbor_r(AnnBuf *a, stream_t *s, int depth) {
    if (depth > 64) return;
    size_t start = stream_tell(s);

    uint8_t b;
    if (stream_peek_u8(s, &b) != 0) return;
    if (b == 0xFF) { stream_read_u8(s, &b); return; } /* break */

    uint8_t major; uint64_t argument; int indefinite;
    if (cbor_read_head(s, &major, &argument, &indefinite) != 0) return;

    char vbuf[128];

    switch (major) {
        case 0: snprintf(vbuf,sizeof(vbuf),"%llu",(unsigned long long)argument); ann_add(a,start,stream_tell(s),"uint",vbuf); break;
        case 1: snprintf(vbuf,sizeof(vbuf),"%lld",(long long)(-(int64_t)argument-1)); ann_add(a,start,stream_tell(s),"nint",vbuf); break;
        case 2: {
            size_t hs = stream_tell(s);
            if (!indefinite) { stream_skip(s, (size_t)argument); snprintf(vbuf,sizeof(vbuf),"{\"length\":%llu}",(unsigned long long)argument); }
            else { while (!stream_eof(s) && *stream_ptr(s) != 0xFF) { uint8_t hdr; stream_read_u8(s,&hdr); uint64_t cn=0; int ci=0; cbor_read_head(s,&hdr,&cn,&ci); stream_skip(s,(size_t)cn); } stream_read_u8(s,&b); snprintf(vbuf,sizeof(vbuf),"{\"indefinite\":true}"); }
            (void)hs;
            ann_add(a,start,stream_tell(s),"bstr",vbuf);
            break;
        }
        case 3: {
            if (!indefinite) { stream_skip(s, (size_t)argument); snprintf(vbuf,sizeof(vbuf),"{\"length\":%llu}",(unsigned long long)argument); }
            else { while (!stream_eof(s) && *stream_ptr(s) != 0xFF) { uint8_t hdr2; stream_read_u8(s,&hdr2); uint64_t cn2=0; int ci2=0; cbor_read_head(s,&hdr2,&cn2,&ci2); stream_skip(s,(size_t)cn2); } stream_read_u8(s,&b); snprintf(vbuf,sizeof(vbuf),"{\"indefinite\":true}"); }
            ann_add(a,start,stream_tell(s),"tstr",vbuf);
            break;
        }
        case 4: {
            if (!indefinite) {
                snprintf(vbuf,sizeof(vbuf),"{\"count\":%llu}",(unsigned long long)argument);
                ann_add(a,start,stream_tell(s),"array",vbuf);
                for (uint64_t i = 0; i < argument; i++) inspect_cbor_r(a,s,depth+1);
            } else {
                ann_add(a,start,stream_tell(s),"array","{\"indefinite\":true}");
                while (!stream_eof(s) && *stream_ptr(s) != 0xFF) inspect_cbor_r(a,s,depth+1);
                stream_read_u8(s,&b);
            }
            break;
        }
        case 5: {
            if (!indefinite) {
                snprintf(vbuf,sizeof(vbuf),"{\"count\":%llu}",(unsigned long long)argument);
                ann_add(a,start,stream_tell(s),"map",vbuf);
                for (uint64_t i = 0; i < argument; i++) { inspect_cbor_r(a,s,depth+1); inspect_cbor_r(a,s,depth+1); }
            } else {
                ann_add(a,start,stream_tell(s),"map","{\"indefinite\":true}");
                while (!stream_eof(s) && *stream_ptr(s) != 0xFF) { inspect_cbor_r(a,s,depth+1); inspect_cbor_r(a,s,depth+1); }
                stream_read_u8(s,&b);
            }
            break;
        }
        case 6:
            snprintf(vbuf,sizeof(vbuf),"{\"tag\":%llu}",(unsigned long long)argument);
            ann_add(a,start,stream_tell(s),"tag",vbuf);
            inspect_cbor_r(a,s,depth+1);
            break;
        case 7: {
            uint8_t add7 = (uint8_t)(/* recompute from first byte */ 0);
            /* Determine add from argument vs expected */
            switch (argument) {
                case 20: ann_add(a,start,stream_tell(s),"false","false"); break;
                case 21: ann_add(a,start,stream_tell(s),"true","true"); break;
                case 22: ann_add(a,start,stream_tell(s),"null","null"); break;
                case 23: ann_add(a,start,stream_tell(s),"undefined","null"); break;
                default:
                    snprintf(vbuf,sizeof(vbuf),"%llu",(unsigned long long)argument);
                    ann_add(a,start,stream_tell(s),"simple",vbuf);
                    break;
            }
            (void)add7;
            break;
        }
    }
}

char *inspect_cbor(const uint8_t *data, size_t len) {
    AnnBuf a; ann_init(&a);
    ann_append_s(&a, "[");
    stream_t s; stream_init(&s, data, len);
    while (!stream_eof(&s))
        inspect_cbor_r(&a, &s, 0);
    ann_append_s(&a, "\n]");
    return a.data;
}

/* =========================================================
 * TLV Inspector
 * ========================================================= */

static void inspect_tlv_r(AnnBuf *a, const uint8_t *data, size_t len,
                           size_t base_offset, int depth);

static void inspect_tlv_r(AnnBuf *a, const uint8_t *data, size_t len,
                           size_t base_offset, int depth) {
    if (depth > 32) return;
    size_t pos = 0;
    while (pos + 8 <= len) {
        size_t field_start = base_offset + pos;
        uint32_t tag  = read_u32_be(data + pos); pos += 4;
        uint32_t vlen = read_u32_be(data + pos); pos += 4;
        if (pos + vlen > len) break;
        size_t field_end = base_offset + pos + vlen;

        char vbuf[128];
        const char *type_name = "unknown";

        switch (tag) {
            case 0x0001: type_name = "string"; break;
            case 0x0002: type_name = "int32";  break;
            case 0x0003: type_name = "int64";  break;
            case 0x0004: type_name = "float64"; break;
            case 0x0005: type_name = "bool";   break;
            case 0x0006: type_name = "bytes";  break;
            case 0x1001: type_name = "sequence"; break;
            case 0x1002: type_name = "record"; break;
            default:
                if (tag >= 0x1000 && tag <= 0x1FFF) type_name = "container";
                break;
        }

        snprintf(vbuf, sizeof(vbuf),
                 "{\"tag\":\"0x%08x\",\"length\":%u}", tag, vlen);
        ann_add(a, field_start, field_end, type_name, vbuf);

        if ((tag >= 0x1000 && tag <= 0x1FFF) && vlen > 0)
            inspect_tlv_r(a, data + pos, vlen, base_offset + pos, depth + 1);

        pos += vlen;
    }
}

char *inspect_tlv(const uint8_t *data, size_t len) {
    AnnBuf a; ann_init(&a);
    ann_append_s(&a, "[");
    inspect_tlv_r(&a, data, len, 0, 0);
    ann_append_s(&a, "\n]");
    return a.data;
}
