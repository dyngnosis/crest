#include "util.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static const char HEX_CHARS[] = "0123456789abcdef";

void hex_encode(const uint8_t *data, size_t len, char *out) {
    for (size_t i = 0; i < len; i++) {
        out[i * 2]     = HEX_CHARS[(data[i] >> 4) & 0xF];
        out[i * 2 + 1] = HEX_CHARS[data[i] & 0xF];
    }
    out[len * 2] = '\0';
}

static int hex_char(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int hex_decode(const char *hex, uint8_t *out, size_t max_len, size_t *written) {
    size_t slen = strlen(hex);
    if (slen % 2 != 0) return -1;
    size_t bytes = slen / 2;
    if (bytes > max_len) return -1;
    for (size_t i = 0; i < bytes; i++) {
        int hi = hex_char(hex[i * 2]);
        int lo = hex_char(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return -1;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    if (written) *written = bytes;
    return 0;
}

/* Big-endian readers */
uint16_t read_u16_be(const uint8_t *p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}
uint32_t read_u32_be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}
uint64_t read_u64_be(const uint8_t *p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
           ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8)  | (uint64_t)p[7];
}

/* Little-endian readers */
uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}
uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint64_t read_u64_le(const uint8_t *p) {
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) |
           ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
           ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

/* Big-endian writers */
void write_u16_be(uint8_t *p, uint16_t v) {
    p[0] = (v >> 8) & 0xFF; p[1] = v & 0xFF;
}
void write_u32_be(uint8_t *p, uint32_t v) {
    p[0] = (v >> 24) & 0xFF; p[1] = (v >> 16) & 0xFF;
    p[2] = (v >> 8)  & 0xFF; p[3] = v & 0xFF;
}
void write_u64_be(uint8_t *p, uint64_t v) {
    p[0] = (v >> 56) & 0xFF; p[1] = (v >> 48) & 0xFF;
    p[2] = (v >> 40) & 0xFF; p[3] = (v >> 32) & 0xFF;
    p[4] = (v >> 24) & 0xFF; p[5] = (v >> 16) & 0xFF;
    p[6] = (v >> 8)  & 0xFF; p[7] = v & 0xFF;
}

/* Little-endian writers */
void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF;
}
void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF;
    p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF;
}
void write_u64_le(uint8_t *p, uint64_t v) {
    p[0] = v & 0xFF;         p[1] = (v >> 8) & 0xFF;
    p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF;
    p[4] = (v >> 32) & 0xFF; p[5] = (v >> 40) & 0xFF;
    p[6] = (v >> 48) & 0xFF; p[7] = (v >> 56) & 0xFF;
}

/* Unsigned LEB128 varint */
int varint_encode(uint64_t v, uint8_t *out, size_t max_len, size_t *written) {
    size_t i = 0;
    do {
        if (i >= max_len) return -1;
        uint8_t byte = v & 0x7F;
        v >>= 7;
        if (v != 0) byte |= 0x80;
        out[i++] = byte;
    } while (v != 0);
    if (written) *written = i;
    return 0;
}

int varint_decode(const uint8_t *in, size_t max_len, uint64_t *out, size_t *consumed) {
    uint64_t result = 0;
    size_t shift = 0;
    size_t i = 0;
    while (i < max_len && i < 10) {
        uint8_t byte = in[i++];
        result |= (uint64_t)(byte & 0x7F) << shift;
        shift += 7;
        if ((byte & 0x80) == 0) {
            if (out) *out = result;
            if (consumed) *consumed = i;
            return 0;
        }
    }
    return -1;
}

/* Signed zigzag varint */
int svarint_encode(int64_t v, uint8_t *out, size_t max_len, size_t *written) {
    uint64_t zz = (uint64_t)((v << 1) ^ (v >> 63));
    return varint_encode(zz, out, max_len, written);
}

int svarint_decode(const uint8_t *in, size_t max_len, int64_t *out, size_t *consumed) {
    uint64_t zz = 0;
    int rc = varint_decode(in, max_len, &zz, consumed);
    if (rc != 0) return rc;
    if (out) *out = (int64_t)((zz >> 1) ^ -(int64_t)(zz & 1));
    return 0;
}

char *crest_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *r = malloc(len + 1);
    if (r) memcpy(r, s, len + 1);
    return r;
}

char *crest_strndup(const char *s, size_t n) {
    if (!s) return NULL;
    size_t len = strnlen(s, n);
    char *r = malloc(len + 1);
    if (r) { memcpy(r, s, len); r[len] = '\0'; }
    return r;
}

void json_escape_string(const char *s, size_t len, char *out, size_t out_max) {
    size_t oi = 0;
    if (out_max < 3) { if (out_max > 0) out[0] = '\0'; return; }
    out[oi++] = '"';
    for (size_t i = 0; i < len && oi < out_max - 4; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"')       { out[oi++] = '\\'; out[oi++] = '"'; }
        else if (c == '\\') { out[oi++] = '\\'; out[oi++] = '\\'; }
        else if (c == '\n') { out[oi++] = '\\'; out[oi++] = 'n'; }
        else if (c == '\r') { out[oi++] = '\\'; out[oi++] = 'r'; }
        else if (c == '\t') { out[oi++] = '\\'; out[oi++] = 't'; }
        else if (c < 0x20) {
            if (oi + 7 < out_max) {
                oi += snprintf(out + oi, out_max - oi, "\\u%04x", c);
            }
        } else {
            out[oi++] = (char)c;
        }
    }
    out[oi++] = '"';
    out[oi] = '\0';
}
