#ifndef CREST_CONVERT_H
#define CREST_CONVERT_H

#include <stddef.h>
#include "value.h"

/* Serialize a Value tree to a JSON string. Caller must free. */
char *value_to_json(const Value *v, int indent);

/* Parse a JSON string into a Value tree. Returns NULL on error. */
Value *json_to_value(const char *json, size_t len);

#endif /* CREST_CONVERT_H */
