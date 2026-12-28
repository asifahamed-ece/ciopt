#include "report.h"
#include "findings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

FunctionReport *function_report_create(const char *name, int lineno, int end_lineno)
{
    FunctionReport *fr = (FunctionReport *)calloc(1, sizeof(FunctionReport));
    if (!fr) return NULL;
    fr->name = strdup(name);
    fr->lineno = lineno;
    fr->end_lineno = end_lineno;
    fr->line_count = end_lineno - lineno + 1;
    fr->severity = SEVERITY_INFO;
    return fr;
}

void function_report_free(FunctionReport *fr)
{
    if (!fr) return;
    free(fr->name);
    if (fr->complexity) complexity_result_free(fr->complexity);
    if (fr->patterns) pattern_analysis_free(fr->patterns);
    if (fr->data_structure) ds_analysis_free(fr->data_structure);
    if (fr->dead_code) dead_code_analysis_free(fr->dead_code);
    for (size_t i = 0; i < fr->findings_count; i++)
        finding_clear(&fr->findings[i]);
    free(fr->findings);
    free(fr);
}

FileReport *file_report_create(const char *filepath, int line_count)
{
    FileReport *fr = (FileReport *)calloc(1, sizeof(FileReport));
    if (!fr) return NULL;
    fr->filepath = strdup(filepath);
    fr->line_count = line_count;
    return fr;
}

void file_report_free(FileReport *fr)
{
    if (!fr) return;
    free(fr->filepath);
    for (size_t i = 0; i < fr->functions_count; i++)
        function_report_free(fr->functions[i]);
    free(fr->functions);
    for (size_t i = 0; i < fr->parse_errors_count; i++)
        free(fr->parse_errors[i]);
    free(fr->parse_errors);
    free(fr);
}

AnalysisReport *analysis_report_create(void)
{
    AnalysisReport *ar = (AnalysisReport *)calloc(1, sizeof(AnalysisReport));
    if (!ar) return NULL;

    /* Generate timestamp */
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", tm_info);
    ar->timestamp = strdup(ts);
    ar->ciopt_version = strdup(CIOPT_VERSION);
    ar->analysis_duration_ms = 0.0;
    ar->complexity_threshold = COMPLEXITY_O_N_SQUARED;
    return ar;
}

void analysis_report_free(AnalysisReport *ar)
{
    if (!ar) return;
    for (size_t i = 0; i < ar->files_count; i++)
        file_report_free(ar->files[i]);
    free(ar->files);
    for (size_t i = 0; i < ar->unparsed_paths_count; i++)
        free(ar->unparsed_paths[i]);
    free(ar->unparsed_paths);
    free(ar->timestamp);
    free(ar->ciopt_version);
    free(ar);
}

int file_report_add_function(FileReport *fr, FunctionReport *func)
{
    if (!fr || !func) return -1;
    if (fr->functions_count >= fr->functions_capacity) {
        size_t new_cap = fr->functions_capacity ? fr->functions_capacity * 2 : 16;
        FunctionReport **new_f = (FunctionReport **)realloc(fr->functions,
            new_cap * sizeof(FunctionReport *));
        if (!new_f) return -1;
        fr->functions = new_f;
        fr->functions_capacity = new_cap;
    }
    fr->functions[fr->functions_count++] = func;
    return 0;
}

int analysis_report_add_file(AnalysisReport *ar, FileReport *fr)
{
    if (!ar || !fr) return -1;
    if (ar->files_count >= ar->files_capacity) {
        size_t new_cap = ar->files_capacity ? ar->files_capacity * 2 : 16;
        FileReport **new_f = (FileReport **)realloc(ar->files,
            new_cap * sizeof(FileReport *));
        if (!new_f) return -1;
        ar->files = new_f;
        ar->files_capacity = new_cap;
    }
    ar->files[ar->files_count++] = fr;
    return 0;
}

static int _append_text(char ***list, size_t *count, const char *text)
{
    char **grown = (char **)realloc(*list, (*count + 1) * sizeof(char *));
    if (!grown) return -1;
    *list = grown;
    grown[*count] = strdup(text);
    if (!grown[*count]) return -1;
    (*count)++;
    return 0;
}

int file_report_add_error(FileReport *fr, const char *error)
{
    if (!fr || !error) return -1;
    return _append_text(&fr->parse_errors, &fr->parse_errors_count, error);
}

int analysis_report_add_unparsed(AnalysisReport *ar, const char *path)
{
    if (!ar || !path) return -1;
    return _append_text(&ar->unparsed_paths, &ar->unparsed_paths_count, path);
}

Severity determine_severity(FunctionReport *func, AnalysisConfig *config)
{
    if (!func || !func->complexity || !config) return SEVERITY_INFO;

    /* Every source of severity is considered and the highest one wins, so a
     * complexity warning can never hide a critical anti-pattern. */
    Severity severity = SEVERITY_INFO;
    ComplexityClass c = func->complexity->estimated_complexity;

    if (c != COMPLEXITY_UNKNOWN && !func->complexity_hidden) {
        if (complexity_class_compare(c, config->complexity_critical_threshold) >= 0)
            severity = SEVERITY_CRITICAL;
        else if (complexity_class_compare(c, config->complexity_warning_threshold) >= 0)
            severity = SEVERITY_WARNING;
    }

    if (func->patterns && func->patterns->critical_count > 0)
        severity = SEVERITY_CRITICAL;

    if (severity < SEVERITY_WARNING &&
        ((func->patterns && func->patterns->warning_count > 0) ||
         (func->complexity && !func->complexity_hidden &&
          func->complexity->warnings_count > 0)))
        severity = SEVERITY_WARNING;

    return severity;
}

bool function_exceeds_threshold(const FunctionReport *func, ComplexityClass threshold)
{
    if (!func || !func->complexity || func->complexity_hidden) return false;
    ComplexityClass c = func->complexity->estimated_complexity;
    return c != COMPLEXITY_UNKNOWN && complexity_class_compare(c, threshold) > 0;
}

bool analysis_exceeds_threshold(const AnalysisReport *ar, ComplexityClass threshold)
{
    if (!ar) return false;
    for (size_t f = 0; f < ar->files_count; f++) {
        for (size_t i = 0; i < ar->files[f]->functions_count; i++) {
            const FunctionReport *func = ar->files[f]->functions[i];
            if (func->severity == SEVERITY_CRITICAL) return true;
            if (function_exceeds_threshold(func, threshold)) return true;
        }
    }
    return false;
}

ComplexityClass analysis_worst_complexity(AnalysisReport *ar)
{
    if (!ar || ar->files_count == 0) return COMPLEXITY_O_1;
    ComplexityClass worst = COMPLEXITY_O_1;
    for (size_t f = 0; f < ar->files_count; f++) {
        for (size_t i = 0; i < ar->files[f]->functions_count; i++) {
            if (ar->files[f]->functions[i]->complexity) {
                ComplexityClass c = ar->files[f]->functions[i]->complexity->estimated_complexity;
                if (complexity_class_compare(c, worst) > 0)
                    worst = c;
            }
        }
    }
    return worst;
}

int analysis_total_issues(AnalysisReport *ar)
{
    if (!ar) return 0;
    int total = 0;
    for (size_t f = 0; f < ar->files_count; f++) {
        FileReport *fr = ar->files[f];
        for (size_t i = 0; i < fr->functions_count; i++) {
            FunctionReport *func = fr->functions[i];
            if (func->patterns) total += (int)func->patterns->count;
            if (func->complexity && !func->complexity_hidden)
                total += (int)func->complexity->warnings_count;
            if (func->dead_code) total += (int)func->dead_code->count; /* Counts per function now */
        }
    }
    return total;
}

int analysis_hidden_findings(const AnalysisReport *ar)
{
    if (!ar) return 0;
    int total = 0;
    for (size_t f = 0; f < ar->files_count; f++) {
        for (size_t i = 0; i < ar->files[f]->functions_count; i++) {
            const FunctionReport *func = ar->files[f]->functions[i];
            for (size_t k = 0; k < func->findings_count; k++)
                total += func->findings[k].hidden;
        }
    }
    return total;
}

int analysis_total_functions(AnalysisReport *ar)
{
    if (!ar) return 0;
    int total = 0;
    for (size_t f = 0; f < ar->files_count; f++)
        total += (int)ar->files[f]->functions_count;
    return total;
}
