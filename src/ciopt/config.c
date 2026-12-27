#include "config.h"
#include "parser/source_loader.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *complexity_class_to_string(ComplexityClass c)
{
    switch (c) {
        case COMPLEXITY_O_1:           return "O(1)";
        case COMPLEXITY_O_LOG_N:       return "O(log n)";
        case COMPLEXITY_O_N:           return "O(n)";
        case COMPLEXITY_O_N_LOG_N:     return "O(n log n)";
        case COMPLEXITY_O_N_SQUARED:   return "O(n^2)";
        case COMPLEXITY_O_N_CUBED:     return "O(n^3)";
        case COMPLEXITY_O_N_K:         return "O(n^k)";
        case COMPLEXITY_O_2_N:         return "O(2^n)";
        case COMPLEXITY_O_N_FACTORIAL: return "O(n!)";
        case COMPLEXITY_UNKNOWN:       return "Unknown";
        default:                       return "?";
    }
}

int complexity_class_rank(ComplexityClass c)
{
    switch (c) {
        case COMPLEXITY_O_1:           return 0;
        case COMPLEXITY_O_LOG_N:       return 1;
        case COMPLEXITY_O_N:           return 2;
        case COMPLEXITY_O_N_LOG_N:     return 3;
        case COMPLEXITY_O_N_SQUARED:   return 4;
        case COMPLEXITY_O_N_CUBED:     return 5;
        case COMPLEXITY_O_N_K:         return 6;
        case COMPLEXITY_O_2_N:         return 7;
        case COMPLEXITY_O_N_FACTORIAL: return 8;
        case COMPLEXITY_UNKNOWN:       return 9;
        default:                       return 9;
    }
}

int complexity_class_compare(ComplexityClass a, ComplexityClass b)
{
    int ra = complexity_class_rank(a);
    int rb = complexity_class_rank(b);
    if (ra < rb) return -1;
    if (ra > rb) return 1;
    return 0;
}

bool complexity_class_parse(const char *text, ComplexityClass *out)
{
    static const struct { const char *text; ComplexityClass value; } names[] = {
        { "O(1)", COMPLEXITY_O_1 },
        { "O(log n)", COMPLEXITY_O_LOG_N },
        { "O(n)", COMPLEXITY_O_N },
        { "O(n log n)", COMPLEXITY_O_N_LOG_N },
        { "O(n^2)", COMPLEXITY_O_N_SQUARED },
        { "O(n\xc2\xb2)", COMPLEXITY_O_N_SQUARED },   /* superscript two */
        { "O(n^3)", COMPLEXITY_O_N_CUBED },
        { "O(n\xc2\xb3)", COMPLEXITY_O_N_CUBED },     /* superscript three */
        { "O(n\xb2)", COMPLEXITY_O_N_SQUARED },       /* the same on Windows, */
        { "O(n\xb3)", COMPLEXITY_O_N_CUBED },         /* where arguments are not UTF-8 */
        { "O(n^k)", COMPLEXITY_O_N_K },
        { "O(2^n)", COMPLEXITY_O_2_N },
        { "O(2\xe2\x81\xbf)", COMPLEXITY_O_2_N },    /* superscript n */
        { "O(n!)", COMPLEXITY_O_N_FACTORIAL },
    };
    if (!text || !out) return false;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strcmp(text, names[i].text) == 0) {
            *out = names[i].value;
            return true;
        }
    }
    return false;
}

/* Default excluded directories */
static const char *DEFAULT_EXCLUDE_DIRS[] = {
    "__pycache__", ".git", ".venv", "venv", "node_modules",
    ".tox", ".eggs", "dist", "build", ".mypy_cache",
    ".svn", ".hg", "CMakeFiles", ".idea", ".vscode"
};
static const size_t DEFAULT_EXCLUDE_COUNT = 15;

/* Default file extensions */
static const char *DEFAULT_EXTENSIONS[] = { ".c", ".h" };
static const size_t DEFAULT_EXT_COUNT = 2;

AnalysisConfig *config_create_default(void)
{
    AnalysisConfig *config = (AnalysisConfig *)calloc(1, sizeof(AnalysisConfig));
    if (!config) return NULL;

    config->complexity_warning_threshold = COMPLEXITY_O_N_SQUARED;
    config->complexity_critical_threshold = COMPLEXITY_O_N_CUBED;
    config->max_nesting_depth = 3;
    config->detect_dead_code = true;
    config->detect_anti_patterns = true;
    config->detect_data_structure_issues = true;
    config->detect_recursion_issues = true;
    config->detect_embedded_issues = true;
    config->report_format = FORMAT_TERMINAL;
    config->output_path = NULL;
    config->include_source = true;
    config->verbose = false;

    /* Copy default extensions */
    config->file_extensions_count = DEFAULT_EXT_COUNT;
    config->file_extensions = (char **)calloc(DEFAULT_EXT_COUNT, sizeof(char *));
    if (config->file_extensions) {
        for (size_t i = 0; i < DEFAULT_EXT_COUNT; i++) {
            config->file_extensions[i] = strdup(DEFAULT_EXTENSIONS[i]);
        }
    }

    /* Copy default exclude dirs */
    config->exclude_dirs_count = DEFAULT_EXCLUDE_COUNT;
    config->exclude_dirs = (char **)calloc(DEFAULT_EXCLUDE_COUNT, sizeof(char *));
    if (config->exclude_dirs) {
        for (size_t i = 0; i < DEFAULT_EXCLUDE_COUNT; i++) {
            config->exclude_dirs[i] = strdup(DEFAULT_EXCLUDE_DIRS[i]);
        }
    }

    return config;
}

static void _free_list(char **list, size_t count)
{
    for (size_t i = 0; list && i < count; i++) free(list[i]);
    free(list);
}

void config_free(AnalysisConfig *config)
{
    if (!config) return;

    free(config->output_path);

    _free_list(config->file_extensions, config->file_extensions_count);
    _free_list(config->exclude_dirs, config->exclude_dirs_count);
    _free_list(config->isr_handlers, config->isr_handlers_count);
    _free_list(config->isr_unsafe_calls, config->isr_unsafe_calls_count);
    _free_list(config->disabled_rules, config->disabled_rules_count);
    free(config);
}

void config_set_threshold(AnalysisConfig *config, ComplexityClass threshold)
{
    config->complexity_warning_threshold = threshold;
    config->complexity_critical_threshold =
        complexity_class_compare(threshold, COMPLEXITY_O_N_CUBED) >= 0
            ? (ComplexityClass)(threshold + 1) : COMPLEXITY_O_N_CUBED;
}

/*============================================================================
 * Rule names
 *============================================================================*/

/* Every finding that can be silenced by name */
static const char *const RULE_NAMES[] = {
    "strcat_in_loop", "strlen_in_loop_condition", "realloc_in_loop", "unsafe_gets",
    "isr_unsafe_call", "isr_mutex", "isr_slow_call", "blocking_in_critical", "task_returns",
    "unreachable"
};

static bool _same_rule(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (*a != *b && !(strchr("-_", *a) && strchr("-_", *b))) return false;
    return *a == *b;
}

static bool _is_known_rule(const char *name)
{
    for (size_t i = 0; i < sizeof(RULE_NAMES) / sizeof(RULE_NAMES[0]); i++)
        if (_same_rule(name, RULE_NAMES[i])) return true;
    return false;
}

bool config_rule_disabled(const AnalysisConfig *config, const char *rule)
{
    for (size_t i = 0; i < config->disabled_rules_count; i++)
        if (_same_rule(config->disabled_rules[i], rule)) return true;
    return false;
}

/*============================================================================
 * Configuration file
 *============================================================================*/

typedef struct {
    AnalysisConfig *config;
    const char *path;
    int line;
    char *error;
    size_t error_size;
} Loader;

/* Always returns false, so that callers can return the result */
static bool _fail(Loader *l, const char *format, ...)
{
    if (!l->error || l->error_size == 0) return false;
    int used = snprintf(l->error, l->error_size, "%s:%d: ", l->path, l->line);
    if (used < 0 || (size_t)used >= l->error_size) return false;
    va_list args;
    va_start(args, format);
    vsnprintf(l->error + used, l->error_size - (size_t)used, format, args);
    va_end(args);
    return false;
}

static char *_trim(char *text)
{
    while (isspace((unsigned char)*text)) text++;
    size_t length = strlen(text);
    while (length > 0 && isspace((unsigned char)text[length - 1])) length--;
    text[length] = '\0';
    return text;
}

static bool _is_function_name(const char *name)
{
    if (isdigit((unsigned char)*name)) return false;
    for (; *name; name++) {
        unsigned char ch = (unsigned char)*name;
        if (!isalnum(ch) && ch != '_' && ch != '$' && ch < 0x80) return false;
    }
    return true;
}

static bool _check_function(Loader *l, const char *name)
{
    return _is_function_name(name) || _fail(l, "'%s' is not a function name", name);
}

static bool _check_rule(Loader *l, const char *name)
{
    return _is_known_rule(name) || _fail(l, "unknown rule '%s'", name);
}

/* Folders are compared by name, so a path would never match */
static bool _check_folder(Loader *l, const char *name)
{
    return !strpbrk(name, "/\\") || _fail(l, "'%s' is a path; use a folder name", name);
}

static bool _append(char ***list, size_t *count, const char *text)
{
    char **grown = (char **)realloc(*list, (*count + 1) * sizeof(char *));
    if (!grown) return false;
    *list = grown;
    grown[*count] = strdup(text);
    if (!grown[*count]) return false;
    (*count)++;
    return true;
}

/* Add the names in a comma-separated value to a list */
static bool _load_list(Loader *l, const char *key, char *value, char ***list, size_t *count,
                       bool (*check)(Loader *l, const char *name))
{
    while (value) {
        char *comma = strchr(value, ',');
        if (comma) *comma = '\0';
        const char *name = _trim(value);
        if (!*name) return _fail(l, "empty name in '%s'", key);
        if (!check(l, name)) return false;
        if (!_append(list, count, name)) return _fail(l, "out of memory");
        value = comma ? comma + 1 : NULL;
    }
    return true;
}

static bool _load_threshold(Loader *l, const char *value)
{
    ComplexityClass threshold;
    if (!*value) return _fail(l, "'threshold' needs a value");
    if (!complexity_class_parse(value, &threshold))
        return _fail(l, "unknown threshold '%s'", value);
    config_set_threshold(l->config, threshold);
    return true;
}

static bool _load_line(Loader *l, char *line)
{
    AnalysisConfig *c = l->config;
    line = _trim(line);
    if (!*line || *line == '#') return true;

    char *equals = strchr(line, '=');
    if (!equals || equals == line) return _fail(l, "expected 'key = value'");
    *equals = '\0';
    const char *key = _trim(line);
    char *value = _trim(equals + 1);

    if (strcmp(key, "threshold") == 0) return _load_threshold(l, value);
    if (strcmp(key, "disable") == 0)
        return _load_list(l, key, value, &c->disabled_rules, &c->disabled_rules_count, _check_rule);
    if (strcmp(key, "exclude_dirs") == 0)
        return _load_list(l, key, value, &c->exclude_dirs, &c->exclude_dirs_count, _check_folder);
    if (strcmp(key, "isr_handlers") == 0)
        return _load_list(l, key, value, &c->isr_handlers, &c->isr_handlers_count, _check_function);
    if (strcmp(key, "isr_unsafe_calls") == 0)
        return _load_list(l, key, value, &c->isr_unsafe_calls, &c->isr_unsafe_calls_count,
                          _check_function);
    return _fail(l, "unknown key '%s'", key);
}

static bool _load_text(Loader *l, char *text, size_t length)
{
    char *end = text + length;
    if (strncmp(text, "\xef\xbb\xbf", 3) == 0) text += 3;
    while (text < end) {
        char *newline = (char *)memchr(text, '\n', (size_t)(end - text));
        char *line_end = newline ? newline : end;
        l->line++;
        if (memchr(text, '\0', (size_t)(line_end - text))) return _fail(l, "not a text file");
        *line_end = '\0';
        if (!_load_line(l, text)) return false;
        text = line_end + 1;
    }
    return true;
}

bool config_load_file(AnalysisConfig *config, const char *path, char *error, size_t error_size)
{
    if (error && error_size > 0) error[0] = '\0';
    if (!config || !path) return false;

    errno = 0;
    SourceFile *file = source_load(path);
    if (!file) {
        if (error)
            snprintf(error, error_size, "cannot read '%s'%s%s", path,
                     errno ? ": " : "", errno ? strerror(errno) : "");
        return false;
    }
    Loader loader = { config, path, 0, error, error_size };
    bool ok = _load_text(&loader, file->content, file->content_len);
    source_free(file);
    return ok;
}
