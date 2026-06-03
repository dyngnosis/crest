#ifndef CREST_DETECT_H
#define CREST_DETECT_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    FMT_UNKNOWN = 0,
    FMT_MSGPACK,
    FMT_CBOR,
    FMT_TLV
} detected_fmt_t;

/* Inspect magic bytes and return the most likely binary format. */
detected_fmt_t detect_format(const uint8_t *data, size_t len);

/* Return a static string name for the format. */
const char *fmt_name(detected_fmt_t fmt);

#endif /* CREST_DETECT_H */
