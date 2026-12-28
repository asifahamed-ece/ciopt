#ifndef CIOPT_SARIF_REPORTER_H
#define CIOPT_SARIF_REPORTER_H

#include "report.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Render analysis report as a SARIF 2.1.0 string.
 * Caller must free the returned string. */
char *render_sarif(AnalysisReport *report);

/* Save SARIF report to file. Returns the output path on success, NULL on failure. */
const char *save_sarif_report(AnalysisReport *report, const char *output_path);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_SARIF_REPORTER_H */
