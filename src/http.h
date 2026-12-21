/* http.h - libmicrohttpd glue: serves the JSON API and the static web/ folder. */
#ifndef HTTP_H
#define HTTP_H

struct MHD_Daemon;

/* Starts the server on the given port. Runs ONE internal thread, so all requests are handled
 * one at a time and the single SQLite connection needs no locking. NULL on failure. */
struct MHD_Daemon *http_start(unsigned port);
void http_stop(struct MHD_Daemon *d);

#endif
