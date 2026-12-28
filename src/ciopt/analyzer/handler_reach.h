#ifndef CIOPT_HANDLER_REACH_H
#define CIOPT_HANDLER_REACH_H

#include "embedded_index.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Which functions of a file run in an interrupt, for rules that only need to
 * know where code runs and not which calls it makes there.
 *============================================================================*/

typedef struct {
    int handler;            /* the handler a path to this function starts with, or -1 */
    int caller;             /* the function before this one on that path, or -1 */
    bool is_certain;        /* nothing on the path asks where the code runs */
    bool is_exclusive;      /* a handler, or called only from handlers in this file */
} Reach;

/* Call found(function, ctx) for each interrupt handler of this file: by its
 * name, its attributes, the settings, or a call that registers it. */
void find_handlers(const FileIndex *index, void (*found)(int function, void *ctx), void *ctx);

/* Call found(name, ctx) for each function of another file that this file
 * registers as a handler. */
void find_outside_handlers(const FileIndex *index, void (*found)(const char *name, void *ctx), void *ctx);

/* One entry per function, or NULL when out of memory. */
Reach *find_reach(const FileIndex *index);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_HANDLER_REACH_H */
