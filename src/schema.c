#include "schema.h"
#include "value.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

/* Error accumulator */
typedef struct {
    char  **msgs;
    int     count;
    int     cap;
} ErrList;

static void err_init(ErrList *e) { e->msgs = NULL; e->count = 0; e->cap = 0; }

static void err_add(ErrList *e, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (e->count >= e->cap) {
        int nc = (e->cap == 0) ? 8 : e->cap * 2;
        char **nb = realloc(e->msgs, (size_t)nc * sizeof(char *));
        if (!nb) return;
        e->msgs = nb; e->cap = nc;
    }
    e->msgs[e->count++] = crest_strdup(buf);
}

static void err_free(ErrList *e) {
    for (int i = 0; i < e->count; i++) free(e->msgs[i]);
    free(e->msgs);
}

/* Look up a key in a map Value */
static const Value *map_get(const Value *map, const char *key) {
    if (!map || map->type != VAL_MAP) return NULL;
    for (int i = 0; i < map->as.map.count; i++)
        if (strcmp(map->as.map.keys[i], key) == 0)
            return map->as.map.vals[i];
    return NULL;
}

static const char *type_name(const Value *v) {
    if (!v) return "null";
    switch (v->type) {
        case VAL_NULL:   return "null";
        case VAL_BOOL:   return "boolean";
        case VAL_INT:    return "integer";
        case VAL_UINT:   return "integer";
        case VAL_FLOAT:  return "number";
        case VAL_STRING: return "string";
        case VAL_BYTES:  return "bytes";
        case VAL_ARRAY:  return "array";
        case VAL_MAP:    return "object";
        case VAL_EXT:    return "ext";
    }
    return "unknown";
}

static void validate_r(const Value *schema, const Value *data,
                        const char *path, ErrList *errs) {
    if (!schema || schema->type != VAL_MAP) return;

    /* "type" keyword */
    const Value *type_v = map_get(schema, "type");
    if (type_v && type_v->type == VAL_STRING) {
        const char *expected = type_v->as.string;
        const char *actual   = type_name(data);
        int ok = 0;
        if (strcmp(expected, "string")  == 0) ok = (data && data->type == VAL_STRING);
        else if (strcmp(expected, "number")  == 0) ok = (data && (data->type == VAL_FLOAT || data->type == VAL_INT || data->type == VAL_UINT));
        else if (strcmp(expected, "integer") == 0) ok = (data && (data->type == VAL_INT || data->type == VAL_UINT));
        else if (strcmp(expected, "boolean") == 0) ok = (data && data->type == VAL_BOOL);
        else if (strcmp(expected, "null")    == 0) ok = (data && data->type == VAL_NULL);
        else if (strcmp(expected, "array")   == 0) ok = (data && data->type == VAL_ARRAY);
        else if (strcmp(expected, "object")  == 0) ok = (data && data->type == VAL_MAP);
        if (!ok) {
            err_add(errs, "%s: expected type '%s', got '%s'", path, expected, actual);
            return; /* further checks would be meaningless */
        }
    }

    /* "enum" keyword */
    const Value *enum_v = map_get(schema, "enum");
    if (enum_v && enum_v->type == VAL_ARRAY) {
        int found = 0;
        for (int i = 0; i < enum_v->as.array.count && !found; i++) {
            const Value *ev = enum_v->as.array.items[i];
            if (!data || !ev) continue;
            if (data->type == VAL_STRING && ev->type == VAL_STRING)
                found = (strcmp(data->as.string, ev->as.string) == 0);
            else if (data->type == VAL_INT && ev->type == VAL_INT)
                found = (data->as.integer == ev->as.integer);
            else if (data->type == VAL_NULL && ev->type == VAL_NULL)
                found = 1;
            else if (data->type == VAL_BOOL && ev->type == VAL_BOOL)
                found = (data->as.boolean == ev->as.boolean);
        }
        if (!found) err_add(errs, "%s: value not in enum", path);
    }

    if (!data) return;

    /* String-specific keywords */
    if (data->type == VAL_STRING) {
        size_t slen = strlen(data->as.string);
        const Value *minLen = map_get(schema, "minLength");
        if (minLen && (minLen->type == VAL_INT || minLen->type == VAL_UINT)) {
            int64_t ml = (minLen->type == VAL_INT) ? minLen->as.integer : (int64_t)minLen->as.uinteger;
            if ((int64_t)slen < ml)
                err_add(errs, "%s: string length %zu < minLength %lld", path, slen, (long long)ml);
        }
        const Value *maxLen = map_get(schema, "maxLength");
        if (maxLen && (maxLen->type == VAL_INT || maxLen->type == VAL_UINT)) {
            int64_t ml = (maxLen->type == VAL_INT) ? maxLen->as.integer : (int64_t)maxLen->as.uinteger;
            if ((int64_t)slen > ml)
                err_add(errs, "%s: string length %zu > maxLength %lld", path, slen, (long long)ml);
        }
    }

    /* Number-specific keywords */
    if (data->type == VAL_INT || data->type == VAL_UINT || data->type == VAL_FLOAT) {
        double num = (data->type == VAL_FLOAT) ? data->as.number :
                     (data->type == VAL_INT)   ? (double)data->as.integer :
                                                 (double)data->as.uinteger;
        const Value *minimum = map_get(schema, "minimum");
        if (minimum) {
            double mn = (minimum->type == VAL_FLOAT) ? minimum->as.number :
                        (minimum->type == VAL_INT)   ? (double)minimum->as.integer :
                                                       (double)minimum->as.uinteger;
            if (num < mn)
                err_add(errs, "%s: value %g < minimum %g", path, num, mn);
        }
        const Value *maximum = map_get(schema, "maximum");
        if (maximum) {
            double mx = (maximum->type == VAL_FLOAT) ? maximum->as.number :
                        (maximum->type == VAL_INT)   ? (double)maximum->as.integer :
                                                       (double)maximum->as.uinteger;
            if (num > mx)
                err_add(errs, "%s: value %g > maximum %g", path, num, mx);
        }
    }

    /* Array-specific: "items" */
    if (data->type == VAL_ARRAY) {
        const Value *items = map_get(schema, "items");
        if (items && items->type == VAL_MAP) {
            for (int i = 0; i < data->as.array.count; i++) {
                char subpath[256];
                snprintf(subpath, sizeof(subpath), "%s[%d]", path, i);
                validate_r(items, data->as.array.items[i], subpath, errs);
            }
        }
    }

    /* Object-specific: "properties", "required" */
    if (data->type == VAL_MAP) {
        const Value *props = map_get(schema, "properties");
        if (props && props->type == VAL_MAP) {
            for (int i = 0; i < props->as.map.count; i++) {
                const char *prop_key = props->as.map.keys[i];
                const Value *prop_schema = props->as.map.vals[i];
                const Value *prop_data  = map_get(data, prop_key);
                char subpath[256];
                snprintf(subpath, sizeof(subpath), "%s.%s", path, prop_key);
                if (prop_data)
                    validate_r(prop_schema, prop_data, subpath, errs);
            }
        }

        const Value *required = map_get(schema, "required");
        if (required && required->type == VAL_ARRAY) {
            for (int i = 0; i < required->as.array.count; i++) {
                const Value *rk = required->as.array.items[i];
                if (!rk || rk->type != VAL_STRING) continue;
                if (!map_get(data, rk->as.string))
                    err_add(errs, "%s: required property '%s' is missing", path, rk->as.string);
            }
        }
    }
}

char *schema_validate(const Value *schema, const Value *data) {
    ErrList errs;
    err_init(&errs);
    validate_r(schema, data, "$", &errs);

    /* Build JSON array of error strings */
    size_t cap = 256;
    char *out = malloc(cap);
    if (!out) { err_free(&errs); return NULL; }
    size_t len = 0;

    out[len++] = '[';
    for (int i = 0; i < errs.count; i++) {
        if (i > 0) { out[len++] = ','; }
        size_t mlen = strlen(errs.msgs[i]);
        size_t needed = len + mlen * 2 + 8;
        while (needed >= cap) {
            cap = cap * 2 + 256;
            char *nb = realloc(out, cap);
            if (!nb) { free(out); err_free(&errs); return NULL; }
            out = nb;
        }
        out[len++] = '"';
        for (size_t j = 0; j < mlen; j++) {
            char c = errs.msgs[i][j];
            if (c == '"')       { out[len++] = '\\'; out[len++] = '"'; }
            else if (c == '\\') { out[len++] = '\\'; out[len++] = '\\'; }
            else                { out[len++] = c; }
        }
        out[len++] = '"';
    }
    out[len++] = ']';
    out[len]   = '\0';

    err_free(&errs);
    return out;
}
