#include "handler.h"
#include "http.h"
#include "value.h"
#include "convert.h"
#include "msgpack.h"
#include "mp_bridge.h"
#include "cbor.h"
#include "tlv.h"
#include "schema.h"
#include "inspect.h"
#include "stream.h"
#include "util.h"
#include "detect.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* =========================================================
 * Format helpers
 * ========================================================= */

/* Decode binary body → Value tree */
static Value *decode_format(const char *format, const uint8_t *data, size_t len) {
    if (strcmp(format, "msgpack") == 0) {
        mp_value_t *mp = NULL;
        if (mp_parse_buf(data, len, &mp) != 0) return NULL;
        /* Convert mp_value_t to Value */
        char *js = mp_to_json(mp, 0);
        mp_free(mp);
        if (!js) return NULL;
        Value *v = json_to_value(js, strlen(js));
        free(js);
        return v;
    } else if (strcmp(format, "cbor") == 0) {
        Value *v = NULL;
        size_t consumed = 0;
        if (cbor_decode(data, len, &v, &consumed) != 0) return NULL;
        return v;
    } else if (strcmp(format, "tlv") == 0) {
        Value *v = NULL;
        if (tlv_parse(data, len, &v) != 0) return NULL;
        return v;
    }
    return NULL;
}


/* =========================================================
 * handle_decode
 * ========================================================= */

void handle_decode(int fd, HttpRequest *req, const char *format) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }
    if (strcmp(format, "msgpack") != 0 &&
        strcmp(format, "cbor")    != 0 &&
        strcmp(format, "tlv")     != 0) {
        send_error(fd, 404, "unknown format");
        return;
    }

    Value *v = decode_format(format, req->body, req->body_len);
    if (!v) {
        send_error(fd, 422, "failed to decode input");
        return;
    }

    char *json = value_to_json(v, 2);
    value_free(v);

    if (!json) {
        send_error(fd, 500, "serialization error");
        return;
    }

    send_json_response(fd, 200, json);
    free(json);
}

/* =========================================================
 * handle_encode
 * ========================================================= */

void handle_encode(int fd, HttpRequest *req, const char *format) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }
    if (strcmp(format, "msgpack") != 0 &&
        strcmp(format, "cbor")    != 0 &&
        strcmp(format, "tlv")     != 0) {
        send_error(fd, 404, "unknown format");
        return;
    }

    Value *v = json_to_value((char *)req->body, req->body_len);
    if (!v) {
        send_error(fd, 400, "invalid JSON body");
        return;
    }

    uint8_t *bin = NULL;
    size_t   blen = 0, cap = 0;
    int rc = -1;

    if (strcmp(format, "msgpack") == 0) {
        rc = msgpack_encode_value(v, &bin, &blen, &cap);
    } else if (strcmp(format, "cbor") == 0) {
        rc = cbor_encode(v, &bin, &blen, &cap);
    } else if (strcmp(format, "tlv") == 0) {
        rc = tlv_encode(v, &bin, &blen, &cap);
    }
    value_free(v);

    if (rc != 0 || !bin) {
        free(bin);
        send_error(fd, 500, "encoding failed");
        return;
    }

    send_binary_response(fd, 200, "application/octet-stream", bin, blen);
    free(bin);
}

/* =========================================================
 * handle_convert
 * ========================================================= */

void handle_convert(int fd, HttpRequest *req, const char *from, const char *to) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }

    const char *valid[] = {"msgpack", "cbor", "tlv", NULL};
    int from_ok = 0, to_ok = 0;
    for (int i = 0; valid[i]; i++) {
        if (strcmp(from, valid[i]) == 0) from_ok = 1;
        if (strcmp(to,   valid[i]) == 0) to_ok   = 1;
    }
    if (!from_ok || !to_ok) {
        send_error(fd, 404, "unknown format");
        return;
    }

    Value *v = decode_format(from, req->body, req->body_len);
    if (!v) {
        send_error(fd, 422, "failed to decode source format");
        return;
    }

    uint8_t *bin = NULL;
    size_t   blen = 0, cap = 0;
    int rc = -1;

    if (strcmp(to, "msgpack") == 0) rc = msgpack_encode_value(v, &bin, &blen, &cap);
    else if (strcmp(to, "cbor") == 0) rc = cbor_encode(v, &bin, &blen, &cap);
    else if (strcmp(to, "tlv")  == 0) rc = tlv_encode(v, &bin, &blen, &cap);

    value_free(v);

    if (rc != 0 || !bin) {
        free(bin);
        send_error(fd, 500, "encoding to target format failed");
        return;
    }

    send_binary_response(fd, 200, "application/octet-stream", bin, blen);
    free(bin);
}

/* =========================================================
 * handle_inspect
 * ========================================================= */

void handle_inspect(int fd, HttpRequest *req, const char *format) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }

    char *result = NULL;
    if (strcmp(format, "msgpack") == 0)
        result = inspect_msgpack(req->body, req->body_len);
    else if (strcmp(format, "cbor") == 0)
        result = inspect_cbor(req->body, req->body_len);
    else if (strcmp(format, "tlv") == 0)
        result = inspect_tlv(req->body, req->body_len);
    else {
        send_error(fd, 404, "unknown format");
        return;
    }

    if (!result) {
        send_error(fd, 500, "inspection failed");
        return;
    }

    send_json_response(fd, 200, result);
    free(result);
}

/* =========================================================
 * handle_validate
 * ========================================================= */

void handle_validate(int fd, HttpRequest *req) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }

    Value *root = json_to_value((char *)req->body, req->body_len);
    if (!root || root->type != VAL_MAP) {
        value_free(root);
        send_error(fd, 400, "body must be JSON object with 'schema' and 'data' keys");
        return;
    }

    const Value *schema_v = NULL, *data_v = NULL;
    for (int i = 0; i < root->as.map.count; i++) {
        if (strcmp(root->as.map.keys[i], "schema") == 0) schema_v = root->as.map.vals[i];
        if (strcmp(root->as.map.keys[i], "data")   == 0) data_v   = root->as.map.vals[i];
    }

    if (!schema_v || !data_v) {
        value_free(root);
        send_error(fd, 400, "missing 'schema' or 'data' field");
        return;
    }

    char *errors = schema_validate(schema_v, data_v);
    value_free(root);

    if (!errors) {
        send_error(fd, 500, "validation engine error");
        return;
    }

    char resp[1024 + strlen(errors)];
    snprintf(resp, sizeof(resp),
             "{\"valid\":%s,\"errors\":%s}",
             (strcmp(errors, "[]") == 0) ? "true" : "false",
             errors);
    free(errors);

    send_json_response(fd, 200, resp);
}

/* =========================================================
 * handle_detect
 * ========================================================= */

void handle_detect(int fd, HttpRequest *req) {
    if (!req->body || req->body_len == 0) {
        send_error(fd, 400, "request body required");
        return;
    }

    detected_fmt_t fmt = detect_format(req->body, req->body_len);

    char preview[256] = "null";

    if (fmt != FMT_UNKNOWN) {
        Value *v = NULL;
        if (fmt == FMT_CBOR) {
            size_t consumed = 0;
            cbor_decode(req->body, req->body_len, &v, &consumed);
        } else if (fmt == FMT_MSGPACK) {
            mp_value_t *mp = NULL;
            if (mp_parse_buf(req->body, req->body_len, &mp) == 0) {
                char *js = mp_to_json(mp, 0);
                mp_free(mp);
                if (js) {
                    v = json_to_value(js, strlen(js));
                    free(js);
                }
            }
        }

        if (v) {
            char *js = value_to_json(v, 0);
            if (js) {
                snprintf(preview, sizeof(preview), "%s", js);
                free(js);
            }
            value_free(v);
        }
    }

    char resp[512];
    snprintf(resp, sizeof(resp),
             "{\"format\":\"%s\",\"size\":%zu,\"preview\":%s}",
             fmt_name(fmt), req->body_len, preview);
    send_json_response(fd, 200, resp);
}

/* =========================================================
 * handle_health
 * ========================================================= */

void handle_health(int fd) {
    send_json_response(fd, 200,
        "{\"status\":\"ok\",\"service\":\"crest\",\"version\":\"1.0.0\"}");
}
