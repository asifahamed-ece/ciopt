#include "api.h"
#include "parser/source_loader.h"
#include "parser/ts_parser.h"
#include "analyzer/complexity_estimator.h"
#include "analyzer/pattern_matcher.h"
#include "analyzer/dead_code_detector.h"
#include "analyzer/call_graph.h"
#include "analyzer/embedded_rules.h"
#include "analyzer/suppression.h"
#include "analyzer/data_structure_analyzer.h"
#include "reporting/baseline.h"
#include "reporting/findings.h"
#include "utils/file_path.h"
#include "utils/hashmap.h"
#include <errno.h>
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

/* A path as a baseline in the current directory would write it */
static char *_relative_to_base(const char *filepath, const char *base)
{
    char *full = path_canonical(filepath);
    char *cwd = base ? NULL : path_canonical(".");
    const char *directory = base ? base : cwd;
    char *relative = full && directory ? path_relative(directory, full) : NULL;
    if (!relative && filepath) relative = strdup(filepath);
    free(full);
    free(cwd);
    return relative;
}

/* What is still needed of a file after its text and syntax tree are gone */
typedef struct {
    FileReport *report;         /* not owned */
    Suppressions *suppressions;
    uint64_t *line_hashes;
    char *fingerprint_path;
    FileCalls *calls;
} PendingFile;

static void _pending_free(PendingFile *file)
{
    suppressions_free(file->suppressions);
    free(file->line_hashes);
    free(file->fingerprint_path);
    file_calls_free(file->calls);
}

static bool _needs_fingerprint_path(const AnalysisConfig *config)
{
    return config->fingerprint_base != NULL || config->baseline == NULL;
}

/* functions[i] belongs to the i-th function of the file; entries may be NULL.
 * They move to the report. */
static PendingFile _prepare_file(FileReport *fr, CioptNode *ast, const SourceFile *sf,
                                 FunctionReport **functions, size_t count, AnalysisConfig *config)
{
    PatternAnalysis **patterns = (PatternAnalysis **)calloc(count + 1, sizeof(*patterns));
    PendingFile file = { .report = fr };
    file.suppressions = suppressions_read(sf->content, sf->content_len);
    file.line_hashes = findings_hash_lines(sf->content, sf->content_len, sf->line_count);
    if (_needs_fingerprint_path(config))
        file.fingerprint_path = _relative_to_base(sf->path, config->fingerprint_base);
    bool ok = patterns && file.suppressions && file.line_hashes &&
              (file.fingerprint_path || !_needs_fingerprint_path(config));
    for (size_t i = 0; i < count; i++) ok = ok && functions[i] && functions[i]->name;

    if (patterns && config->detect_embedded_issues) {
        for (size_t i = 0; i < count; i++) {
            if (!functions[i]) continue;
            if (!functions[i]->patterns)
                functions[i]->patterns = pattern_analysis_create(functions[i]->name);
            patterns[i] = functions[i]->patterns;
        }
        file.calls = file_calls_create(sf->path, count);
        if (!file.calls || detect_embedded_issues(ast, config, patterns, count, file.calls) != 0) {
            ok = false;
            file_calls_free(file.calls);        /* it may point to functions that are freed below */
            file.calls = NULL;
        }
    }
    for (size_t i = 0; i < count; i++) {
        if (!functions[i] || file_report_add_function(fr, functions[i]) == 0) continue;
        function_report_free(functions[i]);
        ok = false;
        file_calls_free(file.calls);
        file.calls = NULL;
    }
    if (!ok) file_report_add_error(fr, "Out of memory during analysis");
    free(patterns);
    return file;
}

/* Settle what is reported for a function, now that all checks have run */
static bool _finish_function(FunctionReport *func, const PendingFile *file, AnalysisConfig *config)
{
    suppressions_apply(file->suppressions, config, func->patterns, func->dead_code);
    bool ok = file->line_hashes &&
              findings_collect(func, config, file->line_hashes, file->report->line_count) == 0;
    if (ok && config->baseline)
        ok = baseline_apply(config->baseline, file->report->filepath, func) == 0;
    if (ok && file->fingerprint_path) findings_set_fingerprints(func, file->fingerprint_path);
    func->severity = determine_severity(func, config);
    return ok;
}

static void _finish_file(PendingFile *file, AnalysisConfig *config)
{
    FileReport *fr = file->report;
    bool ok = true;
    for (size_t i = 0; i < fr->functions_count; i++)
        if (!_finish_function(fr->functions[i], file, config)) ok = false;
    if (!ok) file_report_add_error(fr, "Out of memory during analysis");
}

/* Analyze a single source file. What is left to do goes to pending. */
static FileReport *_analyze_file(SourceFile *sf, AnalysisConfig *config, PendingFile *pending)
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
    if (functions) *pending = _prepare_file(fr, ast, sf, functions, count, config);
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

/* One analysis of any number of paths */
typedef struct {
    AnalysisConfig *config;
    AnalysisConfig *owned;      /* default settings, if the caller gave none */
    AnalysisReport *report;
    HashMap *seen;              /* file id -> FileReport */
    PendingFile *pending;       /* one per file in the report */
    size_t pending_count;
    size_t pending_capacity;
    double start;
} Run;

/* What was found under one path, files already seen included */
typedef struct {
    size_t files;
    size_t functions;
    size_t parse_errors;
} Found;

/* Follow the calls between all files, then settle each file. */
static void _finish_files(Run *run)
{
    size_t count = 0;
    FileCalls **calls = (FileCalls **)calloc(run->pending_count + 1, sizeof(FileCalls *));
    for (size_t i = 0; calls && i < run->pending_count; i++)
        if (run->pending[i].calls) calls[count++] = run->pending[i].calls;
    bool ok = calls && report_interrupt_calls(calls, count) == 0;
    free(calls);
    for (size_t i = 0; i < run->pending_count; i++) {
        if (!ok) file_report_add_error(run->pending[i].report, "Out of memory during analysis");
        _finish_file(&run->pending[i], run->config);
    }
}

/* Frees everything but the report */
static AnalysisReport *_end_run(Run *run, bool ok)
{
    if (ok) _finish_files(run);
    for (size_t i = 0; i < run->pending_count; i++) _pending_free(&run->pending[i]);
    free(run->pending);
    if (ok) {
        run->report->analysis_duration_ms = _now_ms() - run->start;
    } else {
        analysis_report_free(run->report);
        run->report = NULL;
    }
    hashmap_free(run->seen, NULL);
    config_free(run->owned);
    return run->report;
}

static bool _start_run(Run *run, AnalysisConfig *config)
{
    memset(run, 0, sizeof(*run));
    run->start = _now_ms();
    run->owned = config ? NULL : config_create_default();
    run->config = config ? config : run->owned;
    run->report = analysis_report_create();
    run->seen = hashmap_create(0);
    if (run->config && run->report && run->seen) {
        run->report->complexity_threshold = run->config->complexity_warning_threshold;
        baseline_rewind(run->config->baseline);
        return true;
    }
    _end_run(run, false);
    return false;
}

/* Analyze the file and add it to the report. Returns NULL when out of memory. */
static FileReport *_add_file(Run *run, SourceFile *sf)
{
    if (run->pending_count == run->pending_capacity) {
        size_t capacity = run->pending_capacity ? run->pending_capacity * 2 : 16;
        PendingFile *grown = (PendingFile *)realloc(run->pending, capacity * sizeof(PendingFile));
        if (!grown) return NULL;
        run->pending = grown;
        run->pending_capacity = capacity;
    }
    PendingFile pending = { 0 };
    FileReport *fr = _analyze_file(sf, run->config, &pending);
    if (!fr || analysis_report_add_file(run->report, fr) != 0) {
        _pending_free(&pending);
        file_report_free(fr);
        return NULL;
    }
    if (pending.report) run->pending[run->pending_count++] = pending;
    return fr;
}

/* Returns false when out of memory */
static bool _add_source(Run *run, SourceFile *sf, Found *found)
{
    char id[FILE_ID_SIZE];
    bool has_id = path_file_id(sf->path, id);
    FileReport *fr = has_id ? (FileReport *)hashmap_get(run->seen, id) : NULL;
    if (!fr) {
        fr = _add_file(run, sf);
        if (!fr) return false;
        if (has_id && hashmap_put(run->seen, id, fr) != 0) return false;
    }
    found->files++;
    found->functions += fr->functions_count;
    found->parse_errors += fr->parse_errors_count;
    return true;
}

static bool _add_directory(Run *run, const char *path, Found *found)
{
    const AnalysisConfig *config = run->config;
    SourceFile **files = source_scan_directory(path,
        (const char *const *)config->file_extensions, config->file_extensions_count,
        (const char *const *)config->exclude_dirs, config->exclude_dirs_count);
    if (!files) return false;
    bool ok = true;
    for (size_t i = 0; ok && files[i]; i++) ok = _add_source(run, files[i], found);
    source_scan_free(files);
    return ok;
}

/* Returns false with errno set if the path cannot be read */
static bool _add_path(Run *run, const char *path, Found *found)
{
    errno = 0;
    SourceFile *sf = source_load(path);
    bool ok;
    if (sf) {
        ok = _add_source(run, sf, found);
        source_free(sf);
    } else {
        /* Not a readable file: try it as a directory */
        int file_error = errno;
        ok = _add_directory(run, path, found);
        if (!ok && errno == ENOTDIR) errno = file_error;
    }
    if (ok && found->parse_errors > 0 && found->functions == 0)
        ok = analysis_report_add_unparsed(run->report, path) == 0;
    return ok;
}

AnalysisReport *ciopt_analyze(const char *path, AnalysisConfig *config)
{
    Run run;
    Found found = { 0, 0, 0 };
    if (!path || !_start_run(&run, config)) return NULL;
    return _end_run(&run, _add_path(&run, path, &found));
}

AnalysisReport *ciopt_analyze_paths(const char *const *paths, size_t count, AnalysisConfig *config,
                                    char *error, size_t error_size)
{
    Run run;
    if (error && error_size > 0) error[0] = '\0';
    if (!paths || !_start_run(&run, config)) return NULL;

    for (size_t i = 0; i < count; i++) {
        Found found = { 0, 0, 0 };
        bool ok = _add_path(&run, paths[i], &found);
        if (ok && found.files > 0) continue;
        if (error && ok)
            snprintf(error, error_size, "No .c or .h files found in '%s'", paths[i]);
        else if (error)
            snprintf(error, error_size, "Cannot read '%s'%s%s", paths[i],
                     errno ? ": " : "", errno ? strerror(errno) : "");
        return _end_run(&run, false);
    }
    return _end_run(&run, true);
}

AnalysisReport *ciopt_analyze_source(const char *source, const char *filename,
                                      AnalysisConfig *config)
{
    Run run;
    if (!source || !_start_run(&run, config)) return NULL;

    SourceFile *sf = source_from_string(source, filename);
    bool ok = sf && _add_file(&run, sf);
    source_free(sf);
    return _end_run(&run, ok);
}
