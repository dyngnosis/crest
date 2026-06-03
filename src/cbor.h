#ifndef CREST_CBOR_H
#define CREST_CBOR_H

#include <stdint.h>
#include <stddef.h>
#include "value.h"

/* Decode CBOR bytes into a Value tree. Returns 0 on success, -1 on error.
   *consumed is set to the number of bytes read. */
int cbor_decode(const uint8_t *data, size_t len, Value **out, size_t *consumed);

/* Encode a Value tree into CBOR bytes. Appends to buf, len, cap (realloc'd).
   Returns 0 on success. */
int cbor_encode(const Value *v, uint8_t **buf, size_t *len, size_t *cap);

#endif /* CREST_CBOR_H */
