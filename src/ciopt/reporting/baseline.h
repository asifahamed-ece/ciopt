#ifndef CIOPT_BASELINE_H
#define CIOPT_BASELINE_H

#include <stdbool.h>
#include <stddef.h>
#include "report.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * A file of known findings, so that an existing project only sees new ones.
 * To use one, set config->baseline before the analysis.
 *============================================================================*/

typedef struct Baseline Baseline;

/* Returns NULL after writing a message such as "path:3: not a baseline entry"
 * to error. */
Baseline *baseline_load(const char *path, char *error, size_t error_size);
void baseline_free(Baseline *baseline);

/* Start counting again; done at the start of every analysis. May be NULL. */
void baseline_rewind(Baseline *baseline);

/* Hide the findings of a function that are in the baseline: mark them, and
 * remove them from the patterns and unreachable code. Each entry hides only as
 * many findings as it counts. Returns 0, or -1 when out of memory. */
int baseline_apply(Baseline *baseline, const char *filepath, FunctionReport *func);

/* Is there nothing at path that saving a baseline would destroy? */
bool baseline_can_replace(const char *path);

/* Save every finding of a report, the hidden ones included. */
bool baseline_save(const AnalysisReport *report, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_BASELINE_H */
