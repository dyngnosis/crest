#include "http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/socket.h>

#define RECV_BUF_SIZE  8192
#define MAX_HEADER_LEN 16384

static int fd_read_until(int fd, char *buf, size_t max, const char *delim, size_t *written) {
    size_t dlen = strlen(delim);
    size_t pos  = 0;
    while (pos < max - 1) {
        char c;
        ssize_t r = recv(fd, &c, 1, 0);
        if (r <= 0) return (r == 0) ? 1 : -1;
        buf[pos++] = c;
        if (pos >= dlen && memcmp(buf + pos - dlen, delim, dlen) == 0) {
            buf[pos] = '\0';
            if (written) *written = pos;
            return 0;
        }
    }
    return -1; /* overflow */
}

int http_read_request(int fd, HttpRequest *req) {
    memset(req, 0, sizeof(*req));

    /* Read headers until \r\n\r\n */
    char header_buf[MAX_HEADER_LEN];
    size_t header_len = 0;
    if (fd_read_until(fd, header_buf, sizeof(header_buf), "\r\n\r\n", &header_len) != 0)
        return 1;

    /* Parse request line */
    char *line = header_buf;
    char *nl   = strstr(line, "\r\n");
    if (!nl) return -1;
    *nl = '\0';

    char *sp1 = strchr(line, ' ');
    if (!sp1) return -1;
    *sp1 = '\0';
    memset(req->method, 0, sizeof(req->method));
    memcpy(req->method, line,
           strlen(line) < sizeof(req->method) - 1 ? strlen(line) : sizeof(req->method) - 1);
    line = sp1 + 1;

    char *sp2 = strchr(line, ' ');
    if (!sp2) return -1;
    *sp2 = '\0';
    strncpy(req->path, line, sizeof(req->path) - 1);

    /* Parse header fields */
    line = nl + 2; /* after first \r\n */
    while (*line && strncmp(line, "\r\n", 2) != 0) {
        char *eol = strstr(line, "\r\n");
        if (!eol) break;
        *eol = '\0';
        char *colon = strchr(line, ':');
        if (colon) {
            *colon = '\0';
            char *name  = line;
            char *value = colon + 1;
            while (*value == ' ') value++;

            if (strcasecmp(name, "Content-Length") == 0) {
                req->content_length = (size_t)atoll(value);
            } else if (strcasecmp(name, "Content-Type") == 0) {
                strncpy(req->content_type, value, sizeof(req->content_type) - 1);
            }
        }
        line = eol + 2;
    }

    /* Read body */
    if (req->content_length > 0) {
        req->body = malloc(req->content_length + 1);
        if (!req->body) return -1;
        size_t remaining = req->content_length;
        size_t offset    = 0;
        while (remaining > 0) {
            ssize_t r = recv(fd, (char *)req->body + offset, remaining, 0);
            if (r <= 0) { free(req->body); req->body = NULL; return -1; }
            offset    += (size_t)r;
            remaining -= (size_t)r;
        }
        req->body[req->content_length] = '\0';
        req->body_len = req->content_length;
    }

    return 0;
}

void http_request_free(HttpRequest *req) {
    if (req) free(req->body);
}

const char *http_status_text(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 422: return "Unprocessable Entity";
        case 500: return "Internal Server Error";
        default:  return "Unknown";
    }
}

void send_json_response(int fd, int status, const char *body) {
    size_t body_len = body ? strlen(body) : 0;
    char header[256];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, http_status_text(status), body_len);
    send(fd, header, (size_t)hlen, MSG_NOSIGNAL);
    if (body_len > 0)
        send(fd, body, body_len, MSG_NOSIGNAL);
}

void send_binary_response(int fd, int status, const char *content_type,
                          const uint8_t *data, size_t len) {
    char header[256];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, http_status_text(status),
        content_type ? content_type : "application/octet-stream", len);
    send(fd, header, (size_t)hlen, MSG_NOSIGNAL);
    if (len > 0)
        send(fd, data, len, MSG_NOSIGNAL);
}

void send_error(int fd, int status, const char *message) {
    char body[512];
    int blen = snprintf(body, sizeof(body),
                        "{\"error\":\"%s\",\"status\":%d}", message, status);
    char header[256];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, http_status_text(status), blen);
    send(fd, header, (size_t)hlen, MSG_NOSIGNAL);
    send(fd, body,   (size_t)blen, MSG_NOSIGNAL);
}
