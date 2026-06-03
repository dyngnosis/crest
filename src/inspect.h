#ifndef CREST_INSPECT_H
#define CREST_INSPECT_H

#include <stdint.h>
#include <stddef.h>

/* Annotate MessagePack bytes, returning a JSON array of annotation records.
 * Each record: {"offset":N,"end":N,"type":"...","value":...}
 * Caller must free the returned string. Returns NULL on error. */
char *inspect_msgpack(const uint8_t *data, size_t len);

/* Same for CBOR */
char *inspect_cbor(const uint8_t *data, size_t len);

/* Same for TLV */
char *inspect_tlv(const uint8_t *data, size_t len);

#endif /* CREST_INSPECT_H */
