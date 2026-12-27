#ifndef CIOPT_MACRO_TABLE_H
#define CIOPT_MACRO_TABLE_H

#include "ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Store the macros of the source in a PROGRAM node: those with parameters, and
 * those that are only another name or a call, such as
 * `#define printf my_printf`. */
void collect_macros(const char *source, size_t length, CioptNode *program);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_MACRO_TABLE_H */
