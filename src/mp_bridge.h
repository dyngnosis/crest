#ifndef CREST_MP_BRIDGE_H
#define CREST_MP_BRIDGE_H

#include <stdint.h>
#include <stddef.h>
#include "value.h"

/* Encode a shared Value tree to MessagePack bytes.
 * *buf is realloc'd as needed. Returns 0 on success. */
int msgpack_encode_value(const Value *v, uint8_t **buf, size_t *len, size_t *cap);

#endif /* CREST_MP_BRIDGE_H */
