#ifndef CREST_VALUE_H
#define CREST_VALUE_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    VAL_NULL,
    VAL_BOOL,
    VAL_INT,
    VAL_UINT,
    VAL_FLOAT,
    VAL_STRING,
    VAL_BYTES,
    VAL_ARRAY,
    VAL_MAP,
    VAL_EXT
} ValueType;

typedef struct Value Value;

typedef struct {
    char   **keys;
    Value  **vals;
    int      count;
    int      capacity;
} ValueMap;

typedef struct {
    Value **items;
    int     count;
    int     capacity;
} ValueArray;

typedef struct {
    uint8_t *data;
    size_t   len;
} ValueBytes;

typedef struct {
    int8_t   typecode;
    uint8_t *data;
    size_t   len;
} ValueExt;

struct Value {
    ValueType type;
    union {
        int     boolean;
        int64_t integer;
        uint64_t uinteger;
        double   number;
        char    *string;
        ValueBytes bytes;
        ValueArray array;
        ValueMap   map;
        ValueExt   ext;
    } as;
};

Value *value_new_null(void);
Value *value_new_bool(int b);
Value *value_new_int(int64_t i);
Value *value_new_uint(uint64_t u);
Value *value_new_float(double d);
Value *value_new_string(const char *s, size_t len);
Value *value_new_bytes(const uint8_t *data, size_t len);
Value *value_new_array(void);
Value *value_new_map(void);
Value *value_new_ext(int8_t typecode, const uint8_t *data, size_t len);

void value_array_push(Value *arr, Value *item);
void value_map_set(Value *map, const char *key, Value *val);

void value_free(Value *v);

#endif /* CREST_VALUE_H */
