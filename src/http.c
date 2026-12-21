/* http.c - libmicrohttpd glue: serves the JSON API and the static web/ folder. */
#include "http.h"

#include "auth.h"
#include "handlers.h"
#include "util.h"

#include <microhttpd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WEB_ROOT "web"
#define CSP "default-src 'self'; img-src 'self' data:; frame-ancestors 'none'; base-uri 'none'; form-action 'self'"

/* Per-connection state: the request body is collected across several callbacks. */
typedef struct {
    char body[MAX_BODY_BYTES + 1];
    size_t len;
} Conn;

static enum MHD_Result respond(struct MHD_Connection *conn, int status, const char *ctype,
                               const char *cache, void *buf, size_t len, const char *cookie)
{
    struct MHD_Response *r = MHD_create_response_from_buffer(len, buf, MHD_RESPMEM_MUST_FREE);
    if (!r) { free(buf); return MHD_NO; }
    MHD_add_response_header(r, "Content-Type", ctype);
    MHD_add_response_header(r, "Cache-Control", cache);
    MHD_add_response_header(r, "X-Content-Type-Options", "nosniff");
    MHD_add_response_header(r, "Referrer-Policy", "no-referrer");
    MHD_add_response_header(r, "Content-Security-Policy", CSP);
    if (cookie && *cookie) MHD_add_response_header(r, "Set-Cookie", cookie);
    enum MHD_Result rc = MHD_queue_response(conn, (unsigned)status, r);
    MHD_destroy_response(r);
    return rc;
}

static enum MHD_Result respond_error(struct MHD_Connection *conn, int status, const char *msg)
{
    size_t n = strlen(msg) + 40;
    char *body = malloc(n);
    if (!body) return MHD_NO;
    snprintf(body, n, "{\"ok\":false,\"error\":\"%s\"}", msg);
    return respond(conn, status, "application/json; charset=utf-8", "no-store", body, strlen(body), NULL);
}

/* ---- static files ------------------------------------------------------- */

static const char *mime_for(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    static const struct { const char *ext, *type; } types[] = {
        {".html", "text/html; charset=utf-8"}, {".css", "text/css; charset=utf-8"},
        {".js", "application/javascript; charset=utf-8"}, {".svg", "image/svg+xml"},
        {".png", "image/png"}, {".ico", "image/x-icon"}, {".json", "application/json"},
        {".txt", "text/plain; charset=utf-8"}, {".woff2", "font/woff2"},
    };
    for (size_t i = 0; i < sizeof types / sizeof types[0]; i++)
        if (strcmp(dot, types[i].ext) == 0) return types[i].type;
    return "application/octet-stream";
}

/* Maps a URL to a file under web/. Only plain [A-Za-z0-9._/-] names, no "..": no traversal. */
static int build_path(const char *url, char *out, size_t outsz)
{
    size_t n = strlen(url);
    if (url[0] != '/' || n > 120 || strstr(url, "..") || strstr(url, "//")) return -1;
    for (size_t i = 0; i < n; i++) {
        char c = url[i];
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                 c == '.' || c == '_' || c == '-' || c == '/';
        if (!ok) return -1;
    }
    snprintf(out, outsz, WEB_ROOT "%s%s", url, url[n - 1] == '/' ? "index.html" : "");
    return 0;
}

static enum MHD_Result serve_static(struct MHD_Connection *conn, const char *method, const char *url)
{
    char path[200];
    size_t len;
    if (strcmp(method, "GET") != 0 && strcmp(method, "HEAD") != 0)
        return respond_error(conn, 405, "Method not allowed");
    if (build_path(url, path, sizeof path)) return respond_error(conn, 404, "Not found");

    char *buf = read_file(path, &len);
    if (!buf && !strrchr(strrchr(path, '/'), '.')) { /* "/about" -> web/about.html */
        strncat(path, ".html", sizeof path - strlen(path) - 1);
        buf = read_file(path, &len);
    }
    if (!buf) return respond_error(conn, 404, "Not found");
    return respond(conn, 200, mime_for(path),
                   strstr(path, ".woff2") ? "public, max-age=31536000, immutable" : "public, max-age=60", buf, len, NULL);
}

/* ---- API ---------------------------------------------------------------- */

static enum MHD_Result collect_arg(void *cls, enum MHD_ValueKind kind, const char *key, const char *value)
{
    (void)kind;
    Request *rq = cls;
    if (rq->nargs < MAX_ARGS && key && strlen(key) < sizeof rq->args[0].key) {
        strcpy(rq->args[rq->nargs].key, key);
        snprintf(rq->args[rq->nargs].val, sizeof rq->args[0].val, "%s", value ? value : "");
        rq->nargs++;
    }
    return MHD_YES;
}

static enum MHD_Result serve_api(struct MHD_Connection *conn, const char *method, const char *url,
                                 const Conn *c)
{
    Request rq;
    Reply rp;
    memset(&rq, 0, sizeof rq);
    rq.method = method;
    rq.url = url;
    rq.body = c->body;
    rq.body_len = c->len;
    rq.token = MHD_lookup_connection_value(conn, MHD_COOKIE_KIND, SESSION_COOKIE);
    rq.content_type = MHD_lookup_connection_value(conn, MHD_HEADER_KIND, "Content-Type");
    MHD_get_connection_values(conn, MHD_GET_ARGUMENT_KIND, collect_arg, &rq);

    api_dispatch(&rq, &rp);
    if (!rp.body) return respond_error(conn, 500, "Server error");
    return respond(conn, rp.status, "application/json; charset=utf-8", "no-store",
                   rp.body, strlen(rp.body), rp.cookie);
}

/* ---- connection lifecycle ------------------------------------------------ */

static enum MHD_Result on_request(void *cls, struct MHD_Connection *conn, const char *url,
                                  const char *method, const char *version, const char *data,
                                  size_t *data_size, void **con_cls)
{
    (void)cls; (void)version;
    Conn *c = *con_cls;
    if (!c) { /* first call: headers only, no body yet */
        const char *cl = MHD_lookup_connection_value(conn, MHD_HEADER_KIND, "Content-Length");
        if (cl && strtoull(cl, NULL, 10) > MAX_BODY_BYTES)
            return respond_error(conn, 413, "Request body too large");
        c = calloc(1, sizeof *c);
        if (!c) return MHD_NO;
        *con_cls = c;
        return MHD_YES;
    }
    if (*data_size) { /* body bytes (also guards chunked uploads with no Content-Length) */
        if (c->len + *data_size > MAX_BODY_BYTES)
            return respond_error(conn, 413, "Request body too large");
        memcpy(c->body + c->len, data, *data_size);
        c->len += *data_size;
        *data_size = 0;
        return MHD_YES;
    }
    if (strncmp(url, "/api/", 5) == 0) return serve_api(conn, method, url, c);
    return serve_static(conn, method, url);
}

static void on_done(void *cls, struct MHD_Connection *conn, void **con_cls,
                    enum MHD_RequestTerminationCode code)
{
    (void)cls; (void)conn; (void)code;
    free(*con_cls);
    *con_cls = NULL;
}

struct MHD_Daemon *http_start(unsigned port)
{
    return MHD_start_daemon(MHD_USE_AUTO_INTERNAL_THREAD | MHD_USE_ERROR_LOG, (uint16_t)port,
                            NULL, NULL, on_request, NULL,
                            MHD_OPTION_NOTIFY_COMPLETED, on_done, NULL,
                            MHD_OPTION_CONNECTION_TIMEOUT, 30u,
                            MHD_OPTION_CONNECTION_LIMIT, 200u,
                            MHD_OPTION_PER_IP_CONNECTION_LIMIT, 30u,
                            MHD_OPTION_END);
}

void http_stop(struct MHD_Daemon *d)
{
    if (d) MHD_stop_daemon(d);
}
