#ifndef CIOPT_LINKS_H
#define CIOPT_LINKS_H

#include "call_graph.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * All files of a run together. A function is a position in one long list.
 *============================================================================*/

typedef struct {
    FunctionCalls *calls;
    int file;
} Function;

typedef struct {
    FileCalls **files;
    size_t file_count;
    Function *functions;
    int count;
    int *first;             /* per file: its first function */
    HashMap *by_name;       /* what other files can call -> position + 1, or -1 */
    bool failed;            /* out of memory */
} Links;

/* The one function that other files can call by this name, or -1. */
int links_find(const Links *l, const char *name);

/* Do several files define it, or may a macro hide it? */
bool links_is_ambiguous(const Links *l, const char *name);

/* The function that function id calls in this step, or -1. */
int links_target(const Links *l, int id, const CallStep *step);

/* Another definition of the same name in the same file, or -1. */
int links_next_same(const Links *l, int id);

/* The rules that need more than the calls */
void report_linked_tasks(Links *l);
void report_linked_flags(Links *l);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_LINKS_H */
