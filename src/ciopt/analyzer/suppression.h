#ifndef CIOPT_SUPPRESSION_H
#define CIOPT_SUPPRESSION_H

#include <stddef.h>
#include "../config.h"
#include "dead_code_detector.h"
#include "pattern_matcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Findings silenced by `// ciopt-ignore: rule_name` or by the configuration.
 *============================================================================*/

typedef struct Suppressions Suppressions;

/* Read the comments of one file. Returns NULL when out of memory. */
Suppressions *suppressions_read(const char *source, size_t length);
void suppressions_free(Suppressions *s);

/* Remove silenced findings and correct the counts. Any argument may be NULL. */
void suppressions_apply(const Suppressions *s, const AnalysisConfig *config,
                        PatternAnalysis *patterns, DeadCodeAnalysis *dead_code);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_SUPPRESSION_H */
