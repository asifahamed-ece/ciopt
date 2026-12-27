#include "sarif_reporter.h"
#include "findings.h"
#include "json_reporter.h"
#include "../utils/file_path.h"
#include "../utils/string_builder.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INFORMATION_URI "https://github.com/asifahamed-ece/ciopt"
#define FINGERPRINT_KEY "primaryLocationLineHash"

typedef struct {
    const char *id;
    const char *summary;
    const char *help;
} RuleText;

static const RuleText RULE_TEXTS[] = {
    { "strcat_in_loop", "strcat() inside a loop",
      "Keep a pointer to the end of the string and append there." },
    { "strlen_in_loop_condition", "strlen() in a loop condition",
      "Cache the length of the string before the loop." },
    { "realloc_in_loop", "realloc() inside a loop",
      "Pre-allocate memory, or double the capacity when the buffer is full." },
    { "unsafe_gets", "Unsafe gets() call",
      "Use fgets() with a size limit instead." },
    { "isr_unsafe_call", "Unsafe call in an interrupt handler",
      "Use the FromISR variant, or move the call out of the interrupt." },
    { "isr_mutex", "Mutex operation in an interrupt",
      "Do not take or give a mutex in an interrupt." },
    { "isr_slow_call", "Slow call in an interrupt handler",
      "Move slow work out of the interrupt handler." },
    { "blocking_in_critical", "Blocking call in a critical section",
      "Keep critical sections short, and do not call blocking functions in them." },
    { "task_returns", "Task function can return",
      "A FreeRTOS task function must not return." },
    { "missing_volatile", "Waiting for a variable that is not volatile",
      "Declare a variable volatile when an interrupt changes it and a loop waits for it." },
    { "unreachable", "Unreachable code",
      "Remove code after return, break, continue, goto, exit or an endless loop." },
    { "complexity", "Function over the complexity threshold",
      "Reduce the estimated complexity, or raise the threshold." },
    { "unused_variable", "Unused variable",
      "Remove the unused variable." },
};

typedef struct {
    const Finding *finding;
    size_t file_index;
    size_t order;
    size_t rule_index;
    size_t occurrence;      /* 1 for the first of equal findings */
} SarifResult;

typedef struct {
    const char *id;
    const char *summary;
    const char *help;
    const char *level;
} SarifRule;

static bool _append(StringBuilder *sb, const char *text)
{
    return sb_append(sb, text) == 0;
}

static bool _append_char(StringBuilder *sb, char ch)
{
    return sb_append_char(sb, ch) == 0;
}

static int _level_rank(Severity severity)
{
    switch (severity) {
        case SEVERITY_CRITICAL: return 0;
        case SEVERITY_WARNING:  return 1;
        default:                return 2;
    }
}

static const char *_level_name(Severity severity)
{
    switch (severity) {
        case SEVERITY_CRITICAL: return "error";
        case SEVERITY_WARNING:  return "warning";
        default:                return "note";
    }
}

static const RuleText *_rule_text(const char *id)
{
    for (size_t i = 0; i < sizeof(RULE_TEXTS) / sizeof(RULE_TEXTS[0]); i++)
        if (strcmp(id, RULE_TEXTS[i].id) == 0) return &RULE_TEXTS[i];
    return NULL;
}

/*============================================================================
 * Paths and messages
 *============================================================================*/

static bool _append_encoded(StringBuilder *sb, const char *text)
{
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        unsigned char ch = *p;
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '.' || ch == '_' ||
            ch == '~' || ch == '/') {
            if (!_append_char(sb, (char)ch)) return false;
        } else {
            char hex[4];
            snprintf(hex, sizeof(hex), "%%%02X", ch);
            if (!_append(sb, hex)) return false;
        }
    }
    return true;
}

/* A relative URI inside the current directory, or an absolute file:// URI. */
static char *_make_uri(const char *filepath, bool *relative)
{
    char *cwd = path_canonical(".");
    char *file = path_canonical(filepath);
    char *rel = NULL;
    bool inside = false;

    if (cwd && file) {
        size_t length = strlen(cwd);
        bool prefix = length > 0 && strncmp(file, cwd, length) == 0 &&
                      (cwd[length - 1] == '/' || file[length] == '/');
        if (prefix) {
            rel = path_relative(cwd, file);
            inside = rel != NULL;
        }
    }

    StringBuilder *sb = sb_create();
    bool ok = sb != NULL;
    if (ok && inside) {
        ok = _append_encoded(sb, rel);
    } else if (ok) {
        const char *absolute = file ? file : filepath;
        ok = _append(sb, "file://") && (absolute[0] == '/' || _append(sb, "/"));
        if (ok && absolute[0] != '/' && absolute[0] && absolute[1] == ':') {    /* C: */
            ok = _append_char(sb, absolute[0]) && _append_char(sb, ':');
            absolute += 2;
        }
        ok = ok && _append_encoded(sb, absolute);
    }

    char *uri = NULL;
    if (ok) sb_free(sb, &uri);
    else sb_free(sb, NULL);
    if (uri && relative) *relative = inside;
    free(cwd);
    free(file);
    free(rel);
    return uri;
}

static char *_message(const Finding *finding)
{
    const char *description = finding->description ? finding->description : "";
    const char *call_path = finding->call_path;
    if (!call_path || !*call_path) return strdup(description);

    const char *middle = " (call path: ";
    size_t size = strlen(description) + strlen(middle) + strlen(call_path) + 2;
    char *text = (char *)malloc(size);
    if (!text) return NULL;
    snprintf(text, size, "%s%s%s)", description, middle, call_path);
    return text;
}

/*============================================================================
 * Collecting results and rules
 *============================================================================*/

static size_t _count_results(const AnalysisReport *report)
{
    size_t count = 0;
    for (size_t f = 0; f < report->files_count; f++) {
        const FileReport *file = report->files[f];
        for (size_t i = 0; i < file->functions_count; i++) {
            const FunctionReport *func = file->functions[i];
            for (size_t k = 0; k < func->findings_count; k++) {
                const Finding *finding = &func->findings[k];
                if (finding->hidden) continue;
                if (strcmp(finding->rule, COMPLEXITY_RULE) == 0 && func->complexity_hidden)
                    continue;
                count++;
            }
        }
    }
    return count;
}

static size_t _collect_results(const AnalysisReport *report, SarifResult *results)
{
    size_t count = 0;
    for (size_t f = 0; f < report->files_count; f++) {
        const FileReport *file = report->files[f];
        for (size_t i = 0; i < file->functions_count; i++) {
            const FunctionReport *func = file->functions[i];
            for (size_t k = 0; k < func->findings_count; k++) {
                const Finding *finding = &func->findings[k];
                if (finding->hidden) continue;
                if (strcmp(finding->rule, COMPLEXITY_RULE) == 0 && func->complexity_hidden)
                    continue;
                results[count] = (SarifResult){ finding, f, count, 0, 1 };
                count++;
            }
        }
    }
    return count;
}

static int _compare_results(const void *a, const void *b)
{
    const SarifResult *x = (const SarifResult *)a;
    const SarifResult *y = (const SarifResult *)b;
    int rx = _level_rank(x->finding->severity);
    int ry = _level_rank(y->finding->severity);
    if (rx != ry) return rx < ry ? -1 : 1;
    if (x->order != y->order) return x->order < y->order ? -1 : 1;
    return 0;
}

static int _compare_fingerprints(const void *a, const void *b)
{
    const SarifResult *x = (const SarifResult *)a;
    const SarifResult *y = (const SarifResult *)b;
    uint64_t fx = x->finding->fingerprint, fy = y->finding->fingerprint;
    if (fx != fy) return fx < fy ? -1 : 1;
    return (x->order > y->order) - (x->order < y->order);
}

/* Equal findings need different fingerprints, or a reader takes them for one */
static void _number_equal_results(SarifResult *results, size_t count)
{
    if (count > 1) qsort(results, count, sizeof(SarifResult), _compare_fingerprints);
    for (size_t i = 1; i < count; i++)
        if (results[i].finding->fingerprint == results[i - 1].finding->fingerprint)
            results[i].occurrence = results[i - 1].occurrence + 1;
}

static size_t _find_rule(const SarifRule *rules, size_t count, const char *id)
{
    for (size_t i = 0; i < count; i++)
        if (strcmp(rules[i].id, id) == 0) return i;
    return count;
}

static size_t _collect_rules(SarifResult *results, size_t count, SarifRule *rules)
{
    size_t rule_count = 0;
    for (size_t i = 0; i < count; i++) {
        const char *id = results[i].finding->rule;
        size_t index = _find_rule(rules, rule_count, id);
        if (index == rule_count) {
            const RuleText *text = _rule_text(id);
            rules[rule_count++] = (SarifRule){
                id,
                text ? text->summary : id,
                text ? text->help : "See the CiOpt documentation.",
                _level_name(results[i].finding->severity)
            };
            index = rule_count - 1;
        }
        results[i].rule_index = index;
    }
    return rule_count;
}

/*============================================================================
 * Rendering
 *============================================================================*/

static bool _render_rules(StringBuilder *sb, const SarifRule *rules, size_t count)
{
    if (!_append(sb, "          \"rules\": [")) return false;
    if (count == 0) return _append(sb, "]\n");
    for (size_t i = 0; i < count; i++) {
        if (i && !_append(sb, ",")) return false;
        if (!_append(sb, "\n            {\n              \"id\": ") ||
            !json_escape(sb, rules[i].id) ||
            !_append(sb, ",\n              \"shortDescription\": {\"text\": ") ||
            !json_escape(sb, rules[i].summary) ||
            !_append(sb, "},\n              \"help\": {\"text\": ") ||
            !json_escape(sb, rules[i].help) ||
            !_append(sb, "},\n              \"defaultConfiguration\": {\"level\": \"") ||
            !_append(sb, rules[i].level) ||
            !_append(sb, "\"}\n            }"))
            return false;
    }
    return _append(sb, "\n          ]\n");
}

static bool _render_notifications(StringBuilder *sb, const AnalysisReport *report)
{
    size_t rendered = 0;
    for (size_t f = 0; f < report->files_count; f++) {
        const FileReport *file = report->files[f];
        for (size_t e = 0; e < file->parse_errors_count; e++) {
            const char *path = file->filepath ? file->filepath : "";
            const char *problem = file->parse_errors[e] ? file->parse_errors[e] : "";
            size_t size = strlen(path) + strlen(problem) + 3;
            char *text = (char *)malloc(size);
            if (!text) return false;
            snprintf(text, size, "%s: %s", path, problem);
            bool ok = (rendered == 0 || _append(sb, ",")) &&
                      _append(sb, "\n            {\"level\": \"error\", \"message\": {\"text\": ") &&
                      json_escape(sb, text) &&
                      _append(sb, "}}");
            free(text);
            if (!ok) return false;
            rendered++;
        }
    }
    return rendered == 0 || _append(sb, "\n          ");
}

static bool _render_result(StringBuilder *sb, const SarifResult *result,
                           const char *uri, bool relative)
{
    const Finding *finding = result->finding;
    char *message = _message(finding);
    if (!message) return false;

    int start = finding->lineno > 0 ? finding->lineno : 1;
    int end = finding->end_lineno > start ? finding->end_lineno : start;
    bool ok = _append(sb, "    {\n      \"ruleId\": ") &&
              json_escape(sb, finding->rule) &&
              sb_appendf(sb, ",\n      \"ruleIndex\": %zu,\n      \"level\": \"%s\",\n"
                             "      \"message\": {\"text\": ",
                         result->rule_index, _level_name(finding->severity)) == 0 &&
              json_escape(sb, message) &&
              _append(sb, "},\n      \"locations\": [\n        {\n"
                          "          \"physicalLocation\": {\n"
                          "            \"artifactLocation\": {\"uri\": ") &&
              json_escape(sb, uri);
    if (ok && relative)
        ok = _append(sb, ", \"uriBaseId\": \"%SRCROOT%\"");
    if (ok)
        ok = sb_appendf(sb, "},\n            \"region\": {\"startLine\": %d, \"endLine\": %d}\n"
                            "          }\n        }\n      ],\n"
                            "      \"partialFingerprints\": {\"%s\": \"%016" PRIx64 ":%zu\"}\n    }",
                       start, end, FINGERPRINT_KEY, finding->fingerprint, result->occurrence) == 0;
    free(message);
    return ok;
}

static bool _render_top(StringBuilder *sb, const AnalysisReport *report,
                        const SarifResult *results, size_t result_count,
                        const SarifRule *rules, size_t rule_count,
                        char *const *uris, const bool *relative)
{
    const char *version = report->ciopt_version ? report->ciopt_version : CIOPT_VERSION;
    int hidden = analysis_hidden_findings(report);
    bool success = report->unparsed_paths_count == 0;

    if (!_append(sb, "{\n  \"$schema\": \"https://json.schemastore.org/sarif-2.1.0.json\",\n"
                     "  \"version\": \"2.1.0\",\n  \"runs\": [\n    {\n"
                     "      \"tool\": {\n        \"driver\": {\n"
                     "          \"name\": \"CiOpt\",\n          \"version\": ") ||
        !json_escape(sb, version) ||
        !_append(sb, ",\n          \"informationUri\": \"" INFORMATION_URI "\",\n") ||
        !_render_rules(sb, rules, rule_count) ||
        sb_appendf(sb, "        }\n      },\n"
                        "      \"invocations\": [\n        {\n"
                        "          \"executionSuccessful\": %s,\n"
                        "          \"toolExecutionNotifications\": [",
                   success ? "true" : "false") != 0 ||
        !_render_notifications(sb, report) ||
        sb_appendf(sb, "],\n"
                        "          \"properties\": {\"hidden_by_baseline\": %d}\n"
                        "        }\n      ],\n"
                        "      \"properties\": {\"hidden_by_baseline\": %d},\n"
                        "      \"results\": [", hidden, hidden) != 0)
        return false;

    for (size_t i = 0; i < result_count; i++) {
        if (i && !_append(sb, ",")) return false;
        if (!_append(sb, "\n")) return false;
        if (!_render_result(sb, &results[i], uris[results[i].file_index],
                            relative[results[i].file_index]))
            return false;
    }
    if (result_count && !_append(sb, "\n"))
        return false;
    return _append(sb, "]\n    }\n  ]\n}\n");
}

char *render_sarif(AnalysisReport *report)
{
    if (!report) return NULL;

    size_t file_count = report->files_count;
    char **uris = (char **)calloc(file_count + 1, sizeof(char *));
    bool *relative = (bool *)calloc(file_count + 1, sizeof(bool));
    size_t total = _count_results(report);
    SarifResult *results = (SarifResult *)calloc(total + 1, sizeof(SarifResult));
    SarifRule *rules = (SarifRule *)calloc(total + 1, sizeof(SarifRule));
    bool ok = uris && relative && results && rules;

    for (size_t f = 0; ok && f < file_count; f++) {
        uris[f] = _make_uri(report->files[f]->filepath, &relative[f]);
        if (!uris[f]) ok = false;
    }
    size_t result_count = ok ? _collect_results(report, results) : 0;
    _number_equal_results(results, result_count);
    if (ok && result_count > 1)
        qsort(results, result_count, sizeof(SarifResult), _compare_results);
    size_t rule_count = ok ? _collect_rules(results, result_count, rules) : 0;

    StringBuilder *sb = ok ? sb_create() : NULL;
    ok = ok && sb != NULL;
    if (ok)
        ok = _render_top(sb, report, results, result_count, rules, rule_count, uris, relative);

    char *text = NULL;
    if (sb) sb_free(sb, &text);
    if (!ok) {
        free(text);
        text = NULL;
    }
    for (size_t f = 0; uris && f < file_count; f++) free(uris[f]);
    free(uris);
    free(relative);
    free(results);
    free(rules);
    return text;
}

const char *save_sarif_report(AnalysisReport *report, const char *output_path)
{
    if (!report || !output_path) return NULL;
    char *text = render_sarif(report);
    if (!text) return NULL;
    size_t length = strlen(text);
    FILE *fp = fopen(output_path, "wb");
    bool ok = fp && fwrite(text, 1, length, fp) == length;
    if (fp && fclose(fp) != 0) ok = false;
    free(text);
    return ok ? output_path : NULL;
}
