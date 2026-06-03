#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "http.h"
#include "handler.h"

#define LISTEN_PORT  4005
#define LISTEN_BACKLOG 128

static volatile int g_running = 1;

static void sig_handler(int sig) {
    (void)sig;
    g_running = 0;
}

/* Simple path-based router.
 * Returns 0 if the request was handled, -1 if not found. */
static int route(int client_fd, HttpRequest *req) {
    const char *path   = req->path;
    const char *method = req->method;

    /* GET /health */
    if (strcmp(method, "GET") == 0 && strcmp(path, "/health") == 0) {
        handle_health(client_fd);
        return 0;
    }

    /* POST /decode/{format} */
    if (strcmp(method, "POST") == 0 && strncmp(path, "/decode/", 8) == 0) {
        const char *format = path + 8;
        handle_decode(client_fd, req, format);
        return 0;
    }

    /* POST /encode/{format} */
    if (strcmp(method, "POST") == 0 && strncmp(path, "/encode/", 8) == 0) {
        const char *format = path + 8;
        handle_encode(client_fd, req, format);
        return 0;
    }

    /* POST /convert/{from}/{to} */
    if (strcmp(method, "POST") == 0 && strncmp(path, "/convert/", 9) == 0) {
        char tmp[64];
        strncpy(tmp, path + 9, sizeof(tmp) - 1);
        tmp[sizeof(tmp) - 1] = '\0';
        char *slash = strchr(tmp, '/');
        if (!slash) {
            send_error(client_fd, 400, "path must be /convert/{from}/{to}");
            return 0;
        }
        *slash = '\0';
        const char *from = tmp;
        const char *to   = slash + 1;
        handle_convert(client_fd, req, from, to);
        return 0;
    }

    /* POST /inspect/{format} */
    if (strcmp(method, "POST") == 0 && strncmp(path, "/inspect/", 9) == 0) {
        const char *format = path + 9;
        handle_inspect(client_fd, req, format);
        return 0;
    }

    /* POST /validate */
    if (strcmp(method, "POST") == 0 && strcmp(path, "/validate") == 0) {
        handle_validate(client_fd, req);
        return 0;
    }

    /* POST /detect */
    if (strcmp(method, "POST") == 0 && strcmp(path, "/detect") == 0) {
        handle_detect(client_fd, req);
        return 0;
    }

    return -1;
}

int main(void) {
    signal(SIGINT,  sig_handler);
    signal(SIGTERM, sig_handler);
    signal(SIGPIPE, SIG_IGN);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(LISTEN_PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, LISTEN_BACKLOG) < 0) {
        perror("listen");
        close(server_fd);
        return 1;
    }

    fprintf(stdout, "crest listening on port %d\n", LISTEN_PORT);
    fflush(stdout);

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        HttpRequest req;
        int rc = http_read_request(client_fd, &req);
        if (rc == 0) {
            int handled = route(client_fd, &req);
            if (handled != 0) {
                send_error(client_fd, 404, "not found");
            }
            http_request_free(&req);
        }

        close(client_fd);
    }

    close(server_fd);
    return 0;
}
