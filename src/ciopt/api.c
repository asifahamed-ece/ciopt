#include "api.h"
#include "parser/source_loader.h"
#include "parser/ts_parser.h"
#include "analyzer/complexity_estimator.h"
#include "analyzer/pattern_matcher.h"
#include "analyzer/dead_code_detector.h"
#include "analyzer/embedded_rules.h"
#include "analyzer/suppression.h"
#include "analyzer/data_structure_analyzer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Run the per-function detectors. Takes ownership of complexity. Severity is
 * decided later, once the checks that need the whole file have run. */
static FunctionReport *_analyze_function(CioptNode *func_node,
                                         ComplexityResult *complexity,
                                         const AnalysisConfig *config)
{
    FunctionReport *fr = function_report_create(
        func_node->data.func_def.name,
        func_node->lineno,
        func_node->end_lineno);
    if (!fr) {
        complexity_result_free(complexity);
        return NULL;
    }

    fr->complexity = complexity;
    if (config->detect_anti_patterns)
        fr->patterns = detect_patterns(func_node);
    if (config->detect_data_structure_issues)
        fr->data_structure = detect_data_structure_issues(func_node);
    if (config->detect_dead_code)
        fr->dead_code = detect_dead_code(func_node);
    return fr;
}

/* functions[i] belongs to the i-th function of the file; entries may be NULL. */
static void _finish_functions(FileReport *fr, CioptNode *ast, const SourceFile *sf,
                              FunctionReport **functions, size_t count, AnalysisConfig *config)
{
    PatternAnalysis **patterns = (PatternAnalysis **)calloc(count + 1, sizeof(*patterns));
    Suppressions *suppressions = suppressions_read(sf->content, sf->content_len);
    bool ok = patterns && suppressions;
    for (size_t i = 0; i < count; i++) ok = ok && functions[i] && functions[i]->name;

    if (patterns && config->detect_embedded_issues) {
        for (size_t i = 0; i < count; i++) {
            if (!functions[i]) continue;
            if (!functions[i]->patterns)
                functions[i]->patterns = pattern_analysis_create(functions[i]->name);
            patterns[i] = functions[i]->patterns;
        }
        if (detect_embedded_issues(ast, config, patterns, count) != 0) ok = false;
    }
    if (!ok) file_report_add_error(fr, "Out of memory during analysis");

    for (size_t i = 0; i < count; i++) {
        if (!functions[i]) continue;
        suppressions_apply(suppressions, config, functions[i]->patterns, functions[i]->dead_code);
        functions[i]->severity = determine_severity(functions[i], config);
        if (file_report_add_function(fr, functions[i]) != 0) {
            function_report_free(functions[i]);
            file_report_add_error(fr, "Out of memory during analysis");
        }
    }
    suppressions_free(suppressions);
    free(patterns);
}

/* Analyze a single source file */
static FileReport *_analyze_file(SourceFile *sf, AnalysisConfig *config)
{
    if (!sf || !config) return NULL;

    FileReport *fr = file_report_create(sf->path, sf->line_count);
    if (!fr) return NULL;

    if (memchr(sf->content, '\0', sf->content_len))
        file_report_add_error(fr, "File contains NUL bytes; it may be binary or UTF-16");

    TsParseInfo info;
    CioptNode *ast = ts_parse_c_buffer(sf->content, sf->content_len, &info);
    if (!ast) {
        file_report_add_error(fr, "Failed to parse file with Tree-sitter");
        return fr;
    }
    char message[128];
    if (info.out_of_memory) file_report_add_error(fr, "Out of memory while reading the file");
    if (info.first_error_line) {
        snprintf(message, sizeof(message),
                 "Line %d: syntax not understood; results may be incomplete", info.first_error_line);
        file_report_add_error(fr, message);
    }
    if (info.too_deep_line) {
        snprintf(message, sizeof(message),
                 "Line %d: code nested too deeply was skipped", info.too_deep_line);
        file_report_add_error(fr, message);
    }

    /* Costs depend on the other functions in the file, so they come first */
    size_t count = 0, next = 0;
    ComplexityResult **results = estimate_program_complexity(ast, &count);
    if (!results) file_report_add_error(fr, "Out of memory during analysis");
    FunctionReport **functions = (FunctionReport **)calloc(count + 1, sizeof(*functions));
    if (!functions) {
        file_report_add_error(fr, "Out of memory during analysis");
        for (size_t i = 0; results && i < count; i++) complexity_result_free(results[i]);
        count = 0;
    }
    for (size_t i = 0; next < count && i < ast->data.block.stmts.count; i++) {
        CioptNode *stmt = ast->data.block.stmts.nodes[i];
        if (stmt->type != CIOPT_NODE_FUNCTION_DEF) continue;
        functions[next] = _analyze_function(stmt, results[next], config);
        next++;
    }
    free(results);
    if (functions) _finish_functions(fr, ast, sf, functions, count, config);
    free(functions);

    ciopt_node_free(ast);
    return fr;
}

static double _now_ms(void)
{
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) return 0.0;
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void _add_source(AnalysisReport *report, SourceFile *sf, AnalysisConfig *config)
{
    FileReport *fr = _analyze_file(sf, config);
    if (fr && analysis_report_add_file(report, fr) != 0)
        file_report_free(fr);
}

AnalysisReport *ciopt_analyze(const char *path, AnalysisConfig *config)
{
    if (!path) return NULL;

    AnalysisConfig *owned = config ? NULL : config_create_default();
    if (!config) config = owned;
    AnalysisReport *report = config ? analysis_report_create() : NULL;
    if (!report) {
        config_free(owned);
        return NULL;
    }

    double start = _now_ms();
    SourceFile *sf = source_load(path);
    if (sf) {
        _add_source(report, sf, config);
        source_free(sf);
    } else {
        /* Not a readable file: try it as a directory */
        SourceFile **files = source_scan_directory(path,
            (const char *const *)config->file_extensions,
            config->file_extensions_count,
            (const char *const *)config->exclude_dirs,
            config->exclude_dirs_count);
        if (!files) {
            analysis_report_free(report);
            config_free(owned);
            return NULL;
        }
        for (size_t i = 0; files[i] != NULL; i++)
            _add_source(report, files[i], config);
        source_scan_free(files);
    }

    report->analysis_duration_ms = _now_ms() - start;
    config_free(owned);
    return report;
}

AnalysisReport *ciopt_analyze_source(const char *source, const char *filename,
                                      AnalysisConfig *config)
{
    if (!source) return NULL;

    AnalysisConfig *owned = config ? NULL : config_create_default();
    if (!config) config = owned;
    AnalysisReport *report = config ? analysis_report_create() : NULL;
    SourceFile *sf = report ? source_from_string(source, filename) : NULL;
    if (!sf) {
        analysis_report_free(report);
        config_free(owned);
        return NULL;
    }

    double start = _now_ms();
    _add_source(report, sf, config);
    source_free(sf);
    report->analysis_duration_ms = _now_ms() - start;
    config_free(owned);
    return report;
}
