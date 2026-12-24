#ifndef CIOPT_COMPLEXITY_ESTIMATOR_H
#define CIOPT_COMPLEXITY_ESTIMATOR_H

#include <stdbool.h>
#include <stddef.h>
#include "../parser/ast.h"
#include "../config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Big-O complexity estimation engine.
 *
 * One bottom-up rule gives the cost of a function:
 *   - statements in sequence cost as much as the most expensive one;
 *   - a loop costs its number of passes times the cost of one pass;
 *   - a call costs what the called function costs, taken from this file or
 *     from a table of C library functions;
 *   - recursion is solved from the number of calls made on one path and from
 *     how the arguments shrink.
 *
 * Different input sizes (n, m, a string's length) are all treated as n. A cost
 * with no class of its own is rounded up: n^2 log n is reported as O(n^3).
 *============================================================================*/

/* Explanation for a complexity component */
typedef struct {
    char *source;       /* "loop", "recursion", "call" or "note" */
    ComplexityClass complexity;
    int lineno;
    char *description;
    char *detail;
} ComplexityExplanation;

/* Result of complexity estimation for a single function */
typedef struct {
    char *function_name;
    int lineno;
    int end_lineno;
    ComplexityClass estimated_complexity;
    double confidence;          /* 0.0 (guess) to 1.0 (certain) */
    ComplexityExplanation *explanations;
    size_t explanations_count;
    char **warnings;
    size_t warnings_count;
} ComplexityResult;

/* Estimate every function defined at the top level of a program.
 * Returns an array with one result per CIOPT_NODE_FUNCTION_DEF, in source
 * order, or NULL on failure. Free each result, then the array. Also fills in
 * the estimator fields of the AST nodes. */
ComplexityResult **estimate_program_complexity(CioptNode *program, size_t *count);

/* Free a ComplexityResult */
void complexity_result_free(ComplexityResult *result);

/* Worst-case cost of a C library function, or COMPLEXITY_UNKNOWN. */
ComplexityClass get_known_function_complexity(const char *func_name);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_COMPLEXITY_ESTIMATOR_H */
