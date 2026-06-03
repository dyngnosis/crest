#ifndef CREST_HANDLER_H
#define CREST_HANDLER_H

#include "http.h"

/* Route handlers — each takes the connected fd and parsed request */

void handle_decode(int fd, HttpRequest *req, const char *format);
void handle_encode(int fd, HttpRequest *req, const char *format);
void handle_convert(int fd, HttpRequest *req, const char *from, const char *to);
void handle_inspect(int fd, HttpRequest *req, const char *format);
void handle_validate(int fd, HttpRequest *req);
void handle_detect(int fd, HttpRequest *req);
void handle_health(int fd);

#endif /* CREST_HANDLER_H */
