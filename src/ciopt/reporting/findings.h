#ifndef CIOPT_FINDINGS_H
#define CIOPT_FINDINGS_H

#include <stddef.h>
#include <stdint.h>
#include "report.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Everything with a rule name that was found in a function, in one list.
 *============================================================================*/

#define COMPLEXITY_RULE "complexity"

/* A hash of each line without its spaces. Line n is at index n - 1.
 * Returns NULL when out of memory. */
uint64_t *findings_hash_lines(const char *source, size_t length, int line_count);

/* Fill func->findings: patterns, then unreachable code, then a complexity over
 * the threshold. Returns 0, or -1 when out of memory. */
int findings_collect(FunctionReport *func, const AnalysisConfig *config,
                     const uint64_t *line_hashes, int line_count);

/* A number that stays the same when lines move, the file is indented again or
 * the system changes. path uses '/'. detail is the call path or complexity
 * class, or NULL. */
uint64_t finding_fingerprint(const Finding *finding, const char *path,
                             const char *function, const char *detail);

/* The call path or, for a complexity, its class; may be NULL */
const char *finding_detail(const Finding *finding, const FunctionReport *func);

/* Set each finding's fingerprint from path relative to the current directory. */
void findings_set_fingerprints(FunctionReport *func, const char *path);

/* Free the contents of a finding */
void finding_clear(Finding *finding);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_FINDINGS_H */
