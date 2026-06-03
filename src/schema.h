#ifndef CREST_SCHEMA_H
#define CREST_SCHEMA_H

#include "value.h"

/* Validate a Value against a JSON-Schema-like schema Value.
 * Returns a JSON string describing validation errors, or NULL on
 * allocation failure. An empty array "[]" means no errors. */
char *schema_validate(const Value *schema, const Value *data);

#endif /* CREST_SCHEMA_H */
