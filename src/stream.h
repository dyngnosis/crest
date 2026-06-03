#ifndef CREST_STREAM_H
#define CREST_STREAM_H

#include <stdint.h>
#include <stddef.h>

/* Buffered byte-stream reader with bounds checking */
typedef struct {
    const uint8_t *data;
    size_t         len;
    size_t         pos;
} stream_t;

void    stream_init(stream_t *s, const uint8_t *data, size_t len);
int     stream_eof(const stream_t *s);
size_t  stream_remaining(const stream_t *s);
size_t  stream_tell(const stream_t *s);

/* Returns -1 on underflow */
int     stream_read_u8(stream_t *s, uint8_t *out);
int     stream_read_u16_be(stream_t *s, uint16_t *out);
int     stream_read_u32_be(stream_t *s, uint32_t *out);
int     stream_read_u64_be(stream_t *s, uint64_t *out);
int     stream_read_u16_le(stream_t *s, uint16_t *out);
int     stream_read_u32_le(stream_t *s, uint32_t *out);
int     stream_read_u64_le(stream_t *s, uint64_t *out);

/* Read exactly n bytes into buf */
int     stream_read_bytes(stream_t *s, uint8_t *buf, size_t n);

/* Peek at next byte without consuming */
int     stream_peek_u8(const stream_t *s, uint8_t *out);

/* Skip n bytes */
int     stream_skip(stream_t *s, size_t n);

/* Pointer to current position (no copy) */
const uint8_t *stream_ptr(const stream_t *s);

/* Save/restore position */
void    stream_save(const stream_t *s, size_t *saved_pos);
void    stream_restore(stream_t *s, size_t saved_pos);

/* Varint reading */
int     stream_read_varint(stream_t *s, uint64_t *out);

#endif /* CREST_STREAM_H */
