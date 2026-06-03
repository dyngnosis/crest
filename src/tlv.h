#ifndef CREST_TLV_H
#define CREST_TLV_H

#include <stdint.h>
#include <stddef.h>
#include "value.h"

/* Custom TLV format:
 *   [4-byte type tag BE][4-byte length BE][N bytes value]
 *
 * Well-known type tags:
 *   0x0001 = string (UTF-8)
 *   0x0002 = int32 (big-endian signed)
 *   0x0003 = int64 (big-endian signed)
 *   0x0004 = float64 (IEEE 754 big-endian)
 *   0x0005 = bool (1 byte: 0x00 = false, 0x01 = true)
 *   0x0006 = bytes (raw)
 *   0x1001 = sequence (container: value is a TLV sequence)
 *   0x1002 = record (container: alternating string-key TLV + value TLV pairs)
 *
 * Container range: 0x1000–0x1FFF
 */

#define TLV_TYPE_STRING   0x0001
#define TLV_TYPE_INT32    0x0002
#define TLV_TYPE_INT64    0x0003
#define TLV_TYPE_FLOAT64  0x0004
#define TLV_TYPE_BOOL     0x0005
#define TLV_TYPE_BYTES    0x0006
#define TLV_TYPE_SEQUENCE 0x1001
#define TLV_TYPE_RECORD   0x1002

#define TLV_CONTAINER_MIN 0x1000
#define TLV_CONTAINER_MAX 0x1FFF

/* Parse TLV bytes into a Value tree.
   Returns 0 on success, -1 on error. */
int tlv_parse(const uint8_t *data, size_t len, Value **out);

/* Encode a Value tree into TLV bytes.
   *buf is realloc'd as needed. Returns 0 on success. */
int tlv_encode(const Value *v, uint8_t **buf, size_t *len, size_t *cap);

#endif /* CREST_TLV_H */
