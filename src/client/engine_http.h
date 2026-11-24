/* c3: the TUI's engine over c3code-server's HTTP API and its event stream (implements tui/engine.h). */
#ifndef C3_ENGINE_HTTP_H
#define C3_ENGINE_HTTP_H
#include "tui/engine.h"
Engine *engine_http_open(const char *host, int port, const char *token, char *err, unsigned errcap);   /* NULL if unreachable */
#endif
