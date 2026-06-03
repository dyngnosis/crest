#include "stream.h"
#include "util.h"
#include <string.h>

void stream_init(stream_t *s, const uint8_t *data, size_t len) {
    s->data = data;
    s->len  = len;
    s->pos  = 0;
}

int stream_eof(const stream_t *s) {
    return s->pos >= s->len;
}

size_t stream_remaining(const stream_t *s) {
    return (s->pos < s->len) ? s->len - s->pos : 0;
}

size_t stream_tell(const stream_t *s) {
    return s->pos;
}

int stream_read_u8(stream_t *s, uint8_t *out) {
    if (s->pos >= s->len) return -1;
    if (out) *out = s->data[s->pos];
    s->pos++;
    return 0;
}

int stream_read_u16_be(stream_t *s, uint16_t *out) {
    if (s->pos + 2 > s->len) return -1;
    if (out) *out = read_u16_be(s->data + s->pos);
    s->pos += 2;
    return 0;
}

int stream_read_u32_be(stream_t *s, uint32_t *out) {
    if (s->pos + 4 > s->len) return -1;
    if (out) *out = read_u32_be(s->data + s->pos);
    s->pos += 4;
    return 0;
}

int stream_read_u64_be(stream_t *s, uint64_t *out) {
    if (s->pos + 8 > s->len) return -1;
    if (out) *out = read_u64_be(s->data + s->pos);
    s->pos += 8;
    return 0;
}

int stream_read_u16_le(stream_t *s, uint16_t *out) {
    if (s->pos + 2 > s->len) return -1;
    if (out) *out = read_u16_le(s->data + s->pos);
    s->pos += 2;
    return 0;
}

int stream_read_u32_le(stream_t *s, uint32_t *out) {
    if (s->pos + 4 > s->len) return -1;
    if (out) *out = read_u32_le(s->data + s->pos);
    s->pos += 4;
    return 0;
}

int stream_read_u64_le(stream_t *s, uint64_t *out) {
    if (s->pos + 8 > s->len) return -1;
    if (out) *out = read_u64_le(s->data + s->pos);
    s->pos += 8;
    return 0;
}

int stream_read_bytes(stream_t *s, uint8_t *buf, size_t n) {
    if (s->pos + n > s->len) return -1;
    if (buf) memcpy(buf, s->data + s->pos, n);
    s->pos += n;
    return 0;
}

int stream_peek_u8(const stream_t *s, uint8_t *out) {
    if (s->pos >= s->len) return -1;
    if (out) *out = s->data[s->pos];
    return 0;
}

int stream_skip(stream_t *s, size_t n) {
    if (s->pos + n > s->len) return -1;
    s->pos += n;
    return 0;
}

const uint8_t *stream_ptr(const stream_t *s) {
    return s->data + s->pos;
}

void stream_save(const stream_t *s, size_t *saved_pos) {
    *saved_pos = s->pos;
}

void stream_restore(stream_t *s, size_t saved_pos) {
    s->pos = saved_pos;
}

int stream_read_varint(stream_t *s, uint64_t *out) {
    size_t consumed = 0;
    if (s->pos >= s->len) return -1;
    int rc = varint_decode(s->data + s->pos, s->len - s->pos, out, &consumed);
    if (rc == 0) s->pos += consumed;
    return rc;
}
