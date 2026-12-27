#ifndef CIOPT_MACRO_TABLE_H
#define CIOPT_MACRO_TABLE_H

#include "ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Store the macros of the source in a PROGRAM node, without those inside #if 0.
 * Returns false when out of memory. */
bool collect_macros(const char *source, size_t length, CioptNode *program);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_MACRO_TABLE_H */
