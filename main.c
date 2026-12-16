#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>
#include "manager.h"
#include "schema.h"

static void serve_file(struct evhttp_request *req, const char *path, const char *type) {
    if (evhttp_request_get_command(req) != EVHTTP_REQ_GET) {
        manager_error(req, 405, "Only GET is supported");
        return;
    }
    int fd = open(path, O_RDONLY);
    struct stat st;
    struct evbuffer *body = evbuffer_new();
    if (fd < 0 || !body || fstat(fd, &st) < 0 || evbuffer_add_file(body, fd, 0, st.st_size) < 0) {
        if (fd >= 0) close(fd);
        if (body) evbuffer_free(body);
        manager_error(req, 500, "Could not read the page file");
        return;
    }
    evhttp_add_header(evhttp_request_get_output_headers(req), "Content-Type", type);
    evhttp_send_reply(req, 200, NULL, body);
    evbuffer_free(body);
}

static void route(struct evhttp_request *req, void *arg) {
    const char *host = evhttp_find_header(evhttp_request_get_input_headers(req), "Host");
    if (!host || (strcmp(host, "127.0.0.1:8080") && strcmp(host, "localhost:8080"))) {
        manager_error(req, 400, "Invalid Host header");
        return;
    }
    struct evkeyvalq *headers = evhttp_request_get_output_headers(req);
    evhttp_add_header(headers, "X-Content-Type-Options", "nosniff");
    evhttp_add_header(headers, "Content-Security-Policy",
        "default-src 'none'; script-src 'self'; connect-src 'self'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
    const char *path = evhttp_uri_get_path(evhttp_request_get_evhttp_uri(req));
    if (!path) path = "/";
    if (!strcmp(path, "/")) serve_file(req, "public/index.html", "text/html; charset=utf-8");
    else if (!strcmp(path, "/app.js")) serve_file(req, "public/app.js", "text/javascript; charset=utf-8");
    else if (!strncmp(path, "/api/", 5)) manager_api(arg, req, path + 5);
    else manager_error(req, 404, "Page not found");
}

int main(void) {
    umask(0077);
    const char *path = getenv("STUDENT_DB");
    if (!path || !*path) {
        if (mkdir("database", 0700) < 0 && errno != EEXIST) {
            perror("database");
            return 1;
        }
        path = "database/student.db";
    }
    sqlite3 *db = NULL;
    int status = 1;
    if (sqlite3_open(path, &db) != SQLITE_OK || sqlite3_exec(db, schema_sql, NULL, NULL, NULL) != SQLITE_OK) {
        fprintf(stderr, "Database initialization failed: %s\n", db ? sqlite3_errmsg(db) : "Could not allocate a database connection");
        goto done;
    }
    if (!manager_bootstrap(db)) goto done;
    struct event_base *base = event_base_new();
    struct evhttp *http = base ? evhttp_new(base) : NULL;
    if (!http) {
        fprintf(stderr, "Could not initialize the HTTP server\n");
    } else {
        evhttp_set_max_body_size(http, 8192);
        evhttp_set_timeout(http, 30);
        evhttp_set_gencb(http, route, db);
        if (evhttp_bind_socket(http, "127.0.0.1", 8080) == 0) {
            fprintf(stderr, "Student Manager: http://127.0.0.1:8080\n");
            status = event_base_dispatch(base) < 0;
        } else fprintf(stderr, "Could not listen on 127.0.0.1:8080\n");
        evhttp_free(http);
    }
    if (base) event_base_free(base);
done:
    sqlite3_close(db);
    return status;
}
