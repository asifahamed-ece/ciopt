#ifndef CIOPT_EMBEDDED_RULES_H
#define CIOPT_EMBEDDED_RULES_H

#include <stddef.h>
#include "../config.h"
#include "../parser/ast.h"
#include "pattern_matcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Interrupt and RTOS checks. They need the whole file, because a handler may
 * reach a forbidden call through other functions.
 *============================================================================*/

/* Add findings to patterns[i], which belongs to the i-th FUNCTION_DEF directly
 * inside program. Entries may be NULL. Returns 0, or -1 when out of memory. */
int detect_embedded_issues(CioptNode *program, const AnalysisConfig *config,
                           PatternAnalysis **patterns, size_t count);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_EMBEDDED_RULES_H */
