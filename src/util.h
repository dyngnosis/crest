#ifndef CREST_UTIL_H
#define CREST_UTIL_H

#include <stdint.h>
#include <stddef.h>

/* Hex encoding */
void hex_encode(const uint8_t *data, size_t len, char *out);
int  hex_decode(const char *hex, uint8_t *out, size_t max_len, size_t *written);

/* Endian helpers */
uint16_t read_u16_be(const uint8_t *p);
uint32_t read_u32_be(const uint8_t *p);
uint64_t read_u64_be(const uint8_t *p);
uint16_t read_u16_le(const uint8_t *p);
uint32_t read_u32_le(const uint8_t *p);
uint64_t read_u64_le(const uint8_t *p);

void write_u16_be(uint8_t *p, uint16_t v);
void write_u32_be(uint8_t *p, uint32_t v);
void write_u64_be(uint8_t *p, uint64_t v);
void write_u16_le(uint8_t *p, uint16_t v);
void write_u32_le(uint8_t *p, uint32_t v);
void write_u64_le(uint8_t *p, uint64_t v);

/* Varint (unsigned LEB128) */
int varint_encode(uint64_t v, uint8_t *out, size_t max_len, size_t *written);
int varint_decode(const uint8_t *in, size_t max_len, uint64_t *out, size_t *consumed);

/* Signed zigzag varint */
int svarint_encode(int64_t v, uint8_t *out, size_t max_len, size_t *written);
int svarint_decode(const uint8_t *in, size_t max_len, int64_t *out, size_t *consumed);

/* String helpers */
char *crest_strdup(const char *s);
char *crest_strndup(const char *s, size_t n);

/* JSON string escaping */
void json_escape_string(const char *s, size_t len, char *out, size_t out_max);

/* ANSI color codes */
#define ANSI_RESET   "\x1b[0m"
#define ANSI_RED     "\x1b[31m"
#define ANSI_GREEN   "\x1b[32m"
#define ANSI_YELLOW  "\x1b[33m"
#define ANSI_BLUE    "\x1b[34m"
#define ANSI_MAGENTA "\x1b[35m"
#define ANSI_CYAN    "\x1b[36m"
#define ANSI_WHITE   "\x1b[37m"
#define ANSI_BOLD    "\x1b[1m"

#endif /* CREST_UTIL_H */
