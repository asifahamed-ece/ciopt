#include "findings.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*============================================================================
 * Fingerprints: 64-bit FNV-1a
 *============================================================================*/

#define HASH_START UINT64_C(14695981039346656037)

static uint64_t _hash_byte(uint64_t hash, char byte)
{
    return (hash ^ (unsigned char)byte) * UINT64_C(1099511628211);
}

/* The end of the text counts too, so "ab" + "c" is not "a" + "bc" */
static uint64_t _hash_text(uint64_t hash, const char *text)
{
    for (; text && *text; text++) hash = _hash_byte(hash, *text);
    return _hash_byte(hash, '\0');
}

uint64_t *findings_hash_lines(const char *source, size_t length, int line_count)
{
    uint64_t *hashes = (uint64_t *)malloc(((size_t)line_count + 1) * sizeof(uint64_t));
    if (!hashes) return NULL;
    int line = 0;
    hashes[0] = HASH_START;
    for (size_t i = 0; i < length; i++) {
        if (source[i] == '\n' && line + 1 < line_count) hashes[++line] = HASH_START;
        else if (!source[i] || !strchr(" \t\r\n\v\f", source[i]))
            hashes[line] = _hash_byte(hashes[line], source[i]);
    }
    return hashes;
}

uint64_t finding_fingerprint(const Finding *finding, const char *path,
                             const char *function, const char *detail)
{
    char code[17];
    snprintf(code, sizeof(code), "%016" PRIx64, finding->line_hash);
    uint64_t hash = _hash_text(HASH_START, finding->rule);
    hash = _hash_text(hash, path);
    hash = _hash_text(hash, function);
    hash = _hash_text(hash, detail);
    return _hash_text(hash, code);
}

const char *finding_detail(const Finding *finding, const FunctionReport *func)
{
    if (strcmp(finding->rule, COMPLEXITY_RULE) != 0) return finding->call_path;
    return complexity_class_to_string(func->complexity->estimated_complexity);
}

void findings_set_fingerprints(FunctionReport *func, const char *path)
{
    if (!func || !func->findings || !path) return;
    for (size_t i = 0; i < func->findings_count; i++) {
        Finding *finding = &func->findings[i];
        finding->fingerprint = finding_fingerprint(finding, path, func->name,
                                                   finding_detail(finding, func));
    }
}

/*============================================================================
 * Collecting
 *============================================================================*/

static char *_copy(const char *text, bool *ok)
{
    char *copy = strdup(text ? text : "");
    if (!copy) *ok = false;
    return copy;
}

void finding_clear(Finding *finding)
{
    free(finding->rule);
    free(finding->description);
    free(finding->suggestion);
    free(finding->call_path);
}

/* The texts in `from` are copied. The list must have room. */
static bool _add(FunctionReport *func, Finding from)
{
    bool ok = true;
    from.rule = _copy(from.rule, &ok);
    from.description = _copy(from.description, &ok);
    from.suggestion = _copy(from.suggestion, &ok);
    if (from.call_path) from.call_path = _copy(from.call_path, &ok);
    if (ok) func->findings[func->findings_count++] = from;
    else finding_clear(&from);
    return ok;
}

static Severity _pattern_severity(PatternSeverity severity)
{
    return severity == PATTERN_CRITICAL ? SEVERITY_CRITICAL :
           severity == PATTERN_WARNING ? SEVERITY_WARNING : SEVERITY_INFO;
}

/* A complexity is a finding exactly when it alone would cause exit code 2 */
static bool _over_threshold(const FunctionReport *func, const AnalysisConfig *config, bool *critical)
{
    if (!func->complexity) return false;
    ComplexityClass c = func->complexity->estimated_complexity;
    if (c == COMPLEXITY_UNKNOWN) return false;
    *critical = complexity_class_compare(c, config->complexity_critical_threshold) >= 0;
    return *critical || complexity_class_compare(c, config->complexity_warning_threshold) > 0;
}

static bool _add_complexity(FunctionReport *func, const AnalysisConfig *config, uint64_t line_hash)
{
    bool critical;
    if (!_over_threshold(func, config, &critical)) return true;

    const char *format = "%s() is %s; the threshold is %s";
    const char *class = complexity_class_to_string(func->complexity->estimated_complexity);
    const char *limit = complexity_class_to_string(config->complexity_warning_threshold);
    size_t size = strlen(format) + strlen(func->name) + strlen(class) + strlen(limit);
    char *description = (char *)malloc(size);
    if (!description) return false;
    snprintf(description, size, format, func->name, class, limit);

    bool ok = _add(func, (Finding){
        .rule = COMPLEXITY_RULE, .severity = critical ? SEVERITY_CRITICAL : SEVERITY_WARNING,
        .lineno = func->lineno, .end_lineno = func->lineno, .line_hash = line_hash,
        .description = description, .suggestion = "" });
    free(description);
    return ok;
}

int findings_collect(FunctionReport *func, const AnalysisConfig *config,
                     const uint64_t *line_hashes, int line_count)
{
#define LINE_HASH(line) ((line) >= 1 && (line) <= line_count ? line_hashes[(line) - 1] : 0)
    size_t patterns = func->patterns ? func->patterns->count : 0;
    size_t dead = func->dead_code ? func->dead_code->count : 0;
    func->findings = (Finding *)calloc(patterns + dead + 1, sizeof(Finding));
    if (!func->findings) return -1;

    for (size_t i = 0; i < patterns; i++) {
        const AntiPattern *p = &func->patterns->anti_patterns[i];
        if (!_add(func, (Finding){
                .rule = p->name, .severity = _pattern_severity(p->severity),
                .lineno = p->lineno, .end_lineno = p->end_lineno, .line_hash = LINE_HASH(p->lineno),
                .description = p->description, .suggestion = p->suggestion,
                .call_path = p->call_path })) return -1;
    }
    for (size_t i = 0; i < dead; i++) {
        const DeadCodeItem *d = &func->dead_code->items[i];
        if (!_add(func, (Finding){
                .rule = d->kind, .severity = SEVERITY_INFO,
                .lineno = d->lineno, .end_lineno = d->end_lineno, .line_hash = LINE_HASH(d->lineno),
                .description = d->description, .suggestion = d->suggestion })) return -1;
    }
    return _add_complexity(func, config, LINE_HASH(func->lineno)) ? 0 : -1;
#undef LINE_HASH
}
