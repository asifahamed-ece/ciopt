#ifndef CIOPT_REPORT_H
#define CIOPT_REPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../config.h"
#include "../analyzer/complexity_estimator.h"
#include "../analyzer/pattern_matcher.h"
#include "../analyzer/dead_code_detector.h"
#include "../analyzer/data_structure_analyzer.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Analysis report data model.
 *============================================================================*/

/* One finding with a rule name. A function over the threshold is one too, with
 * the rule "complexity". */
typedef struct {
    char *rule;
    Severity severity;
    int lineno;
    int end_lineno;
    char *description;
    char *suggestion;
    char *call_path;        /* or NULL */
    uint64_t line_hash;     /* of the first line, without spaces */
    uint64_t fingerprint;   /* baseline fingerprint, relative to a baseline or cwd */
    bool hidden;            /* in the baseline, so not part of the reports */
} Finding;

typedef struct {
    char *name;
    int lineno;
    int end_lineno;
    int line_count;
    ComplexityResult *complexity;
    PatternAnalysis *patterns;
    DataStructureAnalysis *data_structure;
    Severity severity;
    DeadCodeAnalysis *dead_code;
    Finding *findings;          /* everything above by name, hidden ones too */
    size_t findings_count;
    bool complexity_hidden;     /* over the threshold, but in the baseline */
} FunctionReport;

typedef struct {
    char *filepath;
    int line_count;
    FunctionReport **functions;
    size_t functions_count;
    size_t functions_capacity;
    char **parse_errors;
    size_t parse_errors_count;
} FileReport;

typedef struct {
    FileReport **files;
    size_t files_count;
    size_t files_capacity;
    char *timestamp;
    double analysis_duration_ms;
    char *ciopt_version;
    ComplexityClass complexity_threshold; /* threshold that decides exceeds_threshold */
    char **unparsed_paths;          /* given paths where nothing could be parsed */
    size_t unparsed_paths_count;
} AnalysisReport;

/* Create function report */
FunctionReport *function_report_create(const char *name, int lineno, int end_lineno);

/* Free function report */
void function_report_free(FunctionReport *fr);

/* Create file report */
FileReport *file_report_create(const char *filepath, int line_count);

/* Free file report */
void file_report_free(FileReport *fr);

/* Create analysis report */
AnalysisReport *analysis_report_create(void);

/* Free analysis report (frees all contained data) */
void analysis_report_free(AnalysisReport *ar);

/* Add function report to file report */
int file_report_add_function(FileReport *fr, FunctionReport *func);

/* Add file report to analysis report */
int analysis_report_add_file(AnalysisReport *ar, FileReport *fr);

/* Note that a given path could not be parsed as C */
int analysis_report_add_unparsed(AnalysisReport *ar, const char *path);

/* Add parse error to file report */
int file_report_add_error(FileReport *fr, const char *error);

/* Compute severity for a function report */
Severity determine_severity(FunctionReport *func, AnalysisConfig *config);

/* True if the complexity is known, not hidden by the baseline, and strictly
 * worse than threshold. */
bool function_exceeds_threshold(const FunctionReport *func, ComplexityClass threshold);

/* True if any function is strictly worse than threshold, or is critical. */
bool analysis_exceeds_threshold(const AnalysisReport *ar, ComplexityClass threshold);

/* Get worst complexity across all files */
ComplexityClass analysis_worst_complexity(AnalysisReport *ar);

/* Get total issues across all files */
int analysis_total_issues(AnalysisReport *ar);

/* Get the number of findings hidden by the baseline */
int analysis_hidden_findings(const AnalysisReport *ar);

/* Get total functions across all files */
int analysis_total_functions(AnalysisReport *ar);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_REPORT_H */
