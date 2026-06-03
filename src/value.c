#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

Value *value_new_null(void) {
    Value *v = calloc(1, sizeof(Value));
    if (v) v->type = VAL_NULL;
    return v;
}

Value *value_new_bool(int b) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_BOOL;
    v->as.boolean = b ? 1 : 0;
    return v;
}

Value *value_new_int(int64_t i) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_INT;
    v->as.integer = i;
    return v;
}

Value *value_new_uint(uint64_t u) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_UINT;
    v->as.uinteger = u;
    return v;
}

Value *value_new_float(double d) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_FLOAT;
    v->as.number = d;
    return v;
}

Value *value_new_string(const char *s, size_t len) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_STRING;
    v->as.string = crest_strndup(s, len);
    if (!v->as.string) { free(v); return NULL; }
    return v;
}

Value *value_new_bytes(const uint8_t *data, size_t len) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_BYTES;
    v->as.bytes.len = len;
    if (len > 0) {
        v->as.bytes.data = malloc(len);
        if (!v->as.bytes.data) { free(v); return NULL; }
        memcpy(v->as.bytes.data, data, len);
    } else {
        v->as.bytes.data = NULL;
    }
    return v;
}

Value *value_new_array(void) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_ARRAY;
    v->as.array.items    = NULL;
    v->as.array.count    = 0;
    v->as.array.capacity = 0;
    return v;
}

Value *value_new_map(void) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_MAP;
    v->as.map.keys     = NULL;
    v->as.map.vals     = NULL;
    v->as.map.count    = 0;
    v->as.map.capacity = 0;
    return v;
}

Value *value_new_ext(int8_t typecode, const uint8_t *data, size_t len) {
    Value *v = calloc(1, sizeof(Value));
    if (!v) return NULL;
    v->type = VAL_EXT;
    v->as.ext.typecode = typecode;
    v->as.ext.len = len;
    if (len > 0) {
        v->as.ext.data = malloc(len);
        if (!v->as.ext.data) { free(v); return NULL; }
        memcpy(v->as.ext.data, data, len);
    } else {
        v->as.ext.data = NULL;
    }
    return v;
}

void value_array_push(Value *arr, Value *item) {
    if (!arr || arr->type != VAL_ARRAY) return;
    if (arr->as.array.count >= arr->as.array.capacity) {
        int new_cap = (arr->as.array.capacity == 0) ? 8 : arr->as.array.capacity * 2;
        Value **new_items = realloc(arr->as.array.items, (size_t)new_cap * sizeof(Value *));
        if (!new_items) return;
        arr->as.array.items    = new_items;
        arr->as.array.capacity = new_cap;
    }
    arr->as.array.items[arr->as.array.count++] = item;
}

void value_map_set(Value *map, const char *key, Value *val) {
    if (!map || map->type != VAL_MAP) return;
    /* Check for existing key */
    for (int i = 0; i < map->as.map.count; i++) {
        if (strcmp(map->as.map.keys[i], key) == 0) {
            value_free(map->as.map.vals[i]);
            map->as.map.vals[i] = val;
            return;
        }
    }
    if (map->as.map.count >= map->as.map.capacity) {
        int new_cap = (map->as.map.capacity == 0) ? 8 : map->as.map.capacity * 2;
        char  **new_keys = realloc(map->as.map.keys, (size_t)new_cap * sizeof(char *));
        Value **new_vals = realloc(map->as.map.vals, (size_t)new_cap * sizeof(Value *));
        if (!new_keys || !new_vals) { free(new_keys); free(new_vals); return; }
        map->as.map.keys     = new_keys;
        map->as.map.vals     = new_vals;
        map->as.map.capacity = new_cap;
    }
    map->as.map.keys[map->as.map.count] = crest_strdup(key);
    map->as.map.vals[map->as.map.count] = val;
    map->as.map.count++;
}

void value_free(Value *v) {
    if (!v) return;
    switch (v->type) {
        case VAL_STRING:
            free(v->as.string);
            break;
        case VAL_BYTES:
            free(v->as.bytes.data);
            break;
        case VAL_ARRAY:
            for (int i = 0; i < v->as.array.count; i++)
                value_free(v->as.array.items[i]);
            free(v->as.array.items);
            break;
        case VAL_MAP:
            for (int i = 0; i < v->as.map.count; i++) {
                free(v->as.map.keys[i]);
                value_free(v->as.map.vals[i]);
            }
            free(v->as.map.keys);
            free(v->as.map.vals);
            break;
        case VAL_EXT:
            free(v->as.ext.data);
            break;
        default:
            break;
    }
    free(v);
}
