#ifndef CREST_HTTP_H
#define CREST_HTTP_H

#include <stddef.h>
#include <stdint.h>

#define HTTP_METHOD_MAX  16
#define HTTP_PATH_MAX   512
#define HTTP_CT_MAX     128

typedef struct {
    char    method[HTTP_METHOD_MAX];
    char    path[HTTP_PATH_MAX];
    char    content_type[HTTP_CT_MAX];
    size_t  content_length;
    uint8_t *body;
    size_t   body_len;
} HttpRequest;

typedef struct {
    int     fd;
} HttpConn;

/* Parse an HTTP request from a connected socket.
 * Returns 0 on success, -1 on parse error, 1 on connection close. */
int http_read_request(int fd, HttpRequest *req);

/* Free resources held by a request */
void http_request_free(HttpRequest *req);

/* Response helpers */
void send_json_response(int fd, int status, const char *body);
void send_binary_response(int fd, int status, const char *content_type,
                          const uint8_t *data, size_t len);
void send_error(int fd, int status, const char *message);

/* Status line strings */
const char *http_status_text(int code);

#endif /* CREST_HTTP_H */
