#ifndef CIOPT_JSON_REPORTER_H
#define CIOPT_JSON_REPORTER_H

#include "report.h"
#include "../utils/string_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Append str as a JSON string value (with quotes). NULL becomes null. */
bool json_escape(StringBuilder *sb, const char *str);

/* Append `"key": escaped value` followed by tail. */
bool json_member(StringBuilder *sb, const char *key, const char *value,
                 const char *tail);

/* Render analysis report as a JSON string.
 * Caller must free the returned string. */
char *render_json(AnalysisReport *report);

/* Save JSON report to file. Returns the output path on success, NULL on failure. */
const char *save_json_report(AnalysisReport *report, const char *output_path);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_JSON_REPORTER_H */