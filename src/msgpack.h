#ifndef CREST_MSGPACK_H
#define CREST_MSGPACK_H

#include <stdint.h>
#include <stddef.h>
#include "stream.h"

/* MessagePack value types */
typedef enum {
    MP_NIL     = 0,
    MP_BOOL    = 1,
    MP_INT     = 2,
    MP_UINT    = 3,
    MP_FLOAT32 = 4,
    MP_FLOAT64 = 5,
    MP_STR     = 6,
    MP_BIN     = 7,
    MP_ARRAY   = 8,
    MP_MAP     = 9,
    MP_EXT     = 10
} mp_type_t;

typedef struct mp_value mp_value_t;

typedef struct {
    mp_value_t *key;
    mp_value_t *val;
} mp_kv_t;

struct mp_value {
    mp_type_t type;
    union {
        int      boolean;      /* MP_BOOL */
        int64_t  i64;          /* MP_INT  */
        uint64_t u64;          /* MP_UINT */
        float    f32;          /* MP_FLOAT32 */
        double   f64;          /* MP_FLOAT64 */
        struct {
            uint8_t *data;
            uint32_t len;
        } str;                 /* MP_STR, MP_BIN */
        struct {
            mp_value_t **items;
            uint32_t     count;
        } array;               /* MP_ARRAY */
        struct {
            mp_kv_t  *pairs;
            uint32_t  count;
        } map;                 /* MP_MAP */
        struct {
            int8_t    type_code;
            uint8_t  *data;
            uint32_t  len;
        } ext;                 /* MP_EXT */
    } v;
};

/* Parse a MessagePack value from a stream. Returns 0 on success, -1 on error. */
int mp_parse(stream_t *s, mp_value_t **out);

/* Free a parsed MessagePack value tree */
void mp_free(mp_value_t *v);

/* Serialize a MessagePack value to a growing buffer.
   *buf is realloc'd as needed. *cap is the allocated capacity, *len is the used size.
   Returns 0 on success. */
int mp_encode(const mp_value_t *v, uint8_t **buf, size_t *len, size_t *cap);

/* Render a MessagePack value as a JSON string (caller frees) */
char *mp_to_json(const mp_value_t *v, int indent);

/* Parse msgpack from a raw buffer */
int mp_parse_buf(const uint8_t *data, size_t len, mp_value_t **out);

#endif /* CREST_MSGPACK_H */
