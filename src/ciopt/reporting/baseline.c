#include "baseline.h"
#include "findings.h"
#include "../parser/source_loader.h"
#include "../utils/file_path.h"
#include "../utils/string_builder.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* An entry is "fingerprint count path: function: rule (detail)". Only the first
 * two are read back; the rest is there for people. */
#define HEADER "# ciopt baseline"
#define FORMAT_VERSION " 1"
#define FINGERPRINT_DIGITS 16

typedef struct {
    uint64_t fingerprint;
    unsigned long count;
    unsigned long used;
} Entry;

struct Baseline {
    char *directory;
    Entry *entries;         /* sorted by fingerprint */
    size_t count;
    size_t capacity;
};

/* The path of a file as seen from the directory of the baseline */
static char *_name_file(const char *directory, const char *filepath)
{
    char *full = path_canonical(filepath);
    char *name = full ? path_relative(directory, full) : strdup(filepath);
    free(full);
    return name;
}

static char *_directory_of(const char *path)
{
    char *parent = path_parent(path);
    char *directory = parent ? path_canonical(parent) : NULL;
    free(parent);
    return directory;
}

/*============================================================================
 * Reading
 *============================================================================*/

/* Read "fingerprint count text" */
static bool _parse_entry(const char *line, Entry *entry)
{
    if (strspn(line, "0123456789abcdef") != FINGERPRINT_DIGITS) return false;
    if (line[FINGERPRINT_DIGITS] != ' ') return false;
    const char *count = line + FINGERPRINT_DIGITS + 1;
    size_t digits = strspn(count, "0123456789");
    if (digits < 1 || digits > 9 || count[digits] != ' ' || !count[digits + 1]) return false;
    entry->fingerprint = strtoull(line, NULL, 16);
    entry->count = strtoul(count, NULL, 10);
    entry->used = 0;
    return entry->count > 0;
}

static bool _add_entry(Baseline *b, Entry entry)
{
    if (b->count == b->capacity) {
        size_t capacity = b->capacity ? b->capacity * 2 : 64;
        Entry *grown = (Entry *)realloc(b->entries, capacity * sizeof(Entry));
        if (!grown) return false;
        b->entries = grown;
        b->capacity = capacity;
    }
    b->entries[b->count++] = entry;
    return true;
}

/* Returns NULL, or what is wrong with the line */
static const char *_read_line(Baseline *b, const char *line, int number)
{
    Entry entry;
    if (number == 1) {
        size_t length = strlen(HEADER);
        if (strncmp(line, HEADER, length) != 0) return "not a baseline file";
        return strcmp(line + length, FORMAT_VERSION) == 0 ? NULL : "unsupported baseline version";
    }
    if (*line == '#' || !*line) return NULL;
    if (!_parse_entry(line, &entry)) return "not a baseline entry";
    return _add_entry(b, entry) ? NULL : "out of memory";
}

static char *_skip_byte_order_mark(char *text)
{
    return strncmp(text, "\xef\xbb\xbf", 3) == 0 ? text + 3 : text;
}

/* Changes the text. Returns NULL, or what is wrong with line *number. */
static const char *_read_text(Baseline *b, char *text, size_t length, int *number)
{
    char *end = text + length;
    text = _skip_byte_order_mark(text);
    do {
        char *newline = (char *)memchr(text, '\n', (size_t)(end - text));
        char *line_end = newline ? newline : end;
        char *next = line_end + 1;
        ++*number;
        if (memchr(text, '\0', (size_t)(line_end - text))) return "not a text file";
        if (line_end > text && line_end[-1] == '\r') line_end--;
        *line_end = '\0';
        const char *problem = _read_line(b, text, *number);
        if (problem) return problem;
        text = next;
    } while (text < end);
    return NULL;
}

static int _compare_entries(const void *a, const void *b)
{
    uint64_t x = ((const Entry *)a)->fingerprint, y = ((const Entry *)b)->fingerprint;
    return (x > y) - (x < y);
}

/* An entry can be there twice after a merge. The higher count wins. */
static void _sort_entries(Baseline *b)
{
    size_t kept = 0;
    if (b->count > 1) qsort(b->entries, b->count, sizeof(Entry), _compare_entries);
    for (size_t i = 0; i < b->count; i++) {
        Entry entry = b->entries[i];
        Entry *last = kept > 0 ? &b->entries[kept - 1] : NULL;
        if (!last || last->fingerprint != entry.fingerprint) b->entries[kept++] = entry;
        else if (last->count < entry.count) last->count = entry.count;
    }
    b->count = kept;
}

Baseline *baseline_load(const char *path, char *error, size_t error_size)
{
    errno = 0;
    SourceFile *file = source_load(path);
    Baseline *b = file ? (Baseline *)calloc(1, sizeof(Baseline)) : NULL;
    if (b) b->directory = _directory_of(path);
    if (!b || !b->directory) {
        snprintf(error, error_size, "Cannot read baseline '%s'%s%s", path,
                 errno ? ": " : "", errno ? strerror(errno) : "");
        source_free(file);
        baseline_free(b);
        return NULL;
    }
    int line = 0;
    const char *problem = _read_text(b, file->content, file->content_len, &line);
    source_free(file);
    if (problem) {
        snprintf(error, error_size, "%s:%d: %s", path, line, problem);
        baseline_free(b);
        return NULL;
    }
    _sort_entries(b);
    return b;
}

void baseline_free(Baseline *b)
{
    if (!b) return;
    free(b->directory);
    free(b->entries);
    free(b);
}

/*============================================================================
 * Hiding findings
 *============================================================================*/

void baseline_rewind(Baseline *b)
{
    for (size_t i = 0; b && i < b->count; i++) b->entries[i].used = 0;
}

static bool _take(Baseline *b, uint64_t fingerprint)
{
    Entry key = { fingerprint, 0, 0 };
    Entry *entry = b->count == 0 ? NULL :
        (Entry *)bsearch(&key, b->entries, b->count, sizeof(Entry), _compare_entries);
    if (!entry || entry->used == entry->count) return false;
    entry->used++;
    return true;
}

/* A known complexity stays known when the function gets better */
static bool _take_complexity(Baseline *b, const Finding *finding, const char *path,
                             const FunctionReport *func)
{
    for (int c = (int)func->complexity->estimated_complexity; c < (int)COMPLEXITY_UNKNOWN; c++) {
        const char *class = complexity_class_to_string((ComplexityClass)c);
        if (_take(b, finding_fingerprint(finding, path, func->name, class))) return true;
    }
    return false;
}

/* Patterns and unreachable code are visited in the order of the findings */
static bool _next_is_hidden(void *ctx)
{
    const Finding **next = (const Finding **)ctx;
    return (*next)++->hidden;
}

static bool _pattern_hidden(const AntiPattern *pattern, void *ctx)
{
    (void)pattern;
    return _next_is_hidden(ctx);
}

static bool _dead_code_hidden(const DeadCodeItem *item, void *ctx)
{
    (void)item;
    return _next_is_hidden(ctx);
}

int baseline_apply(Baseline *b, const char *filepath, FunctionReport *func)
{
    if (func->findings_count == 0) return 0;
    char *path = _name_file(b->directory, filepath);
    if (!path) return -1;

    for (size_t i = 0; i < func->findings_count; i++) {
        Finding *finding = &func->findings[i];
        finding->fingerprint = finding_fingerprint(finding, path, func->name,
                                                   finding_detail(finding, func));
        if (strcmp(finding->rule, COMPLEXITY_RULE) == 0)
            finding->hidden = func->complexity_hidden = _take_complexity(b, finding, path, func);
        else
            finding->hidden = _take(b, finding->fingerprint);
    }
    free(path);

    const Finding *next = func->findings;
    pattern_analysis_remove_if(func->patterns, _pattern_hidden, &next);
    dead_code_analysis_remove_if(func->dead_code, _dead_code_hidden, &next);
    return 0;
}

/*============================================================================
 * Writing
 *============================================================================*/

typedef struct {
    uint64_t fingerprint;
    const char *path;
    const char *function;
    const char *rule;
    const char *detail;     /* or "" */
} Row;

static int _compare_rows(const void *a, const void *b)
{
    const Row *x = (const Row *)a, *y = (const Row *)b;
    int order = strcmp(x->path, y->path);
    if (order == 0) order = strcmp(x->function, y->function);
    if (order == 0) order = strcmp(x->rule, y->rule);
    if (order == 0) order = strcmp(x->detail, y->detail);
    if (order == 0) order = (x->fingerprint > y->fingerprint) - (x->fingerprint < y->fingerprint);
    return order;
}

static size_t _count_findings(const AnalysisReport *report)
{
    size_t count = 0;
    for (size_t f = 0; f < report->files_count; f++)
        for (size_t i = 0; i < report->files[f]->functions_count; i++)
            count += report->files[f]->functions[i]->findings_count;
    return count;
}

static size_t _add_rows(Row *rows, const FileReport *file, const char *path)
{
    size_t count = 0;
    for (size_t i = 0; i < file->functions_count; i++) {
        const FunctionReport *func = file->functions[i];
        for (size_t k = 0; k < func->findings_count; k++) {
            const Finding *finding = &func->findings[k];
            const char *detail = finding_detail(finding, func);
            rows[count++] = (Row){
                finding_fingerprint(finding, path, func->name, detail),
                path, func->name, finding->rule, detail ? detail : "" };
        }
    }
    return count;
}

/* A file name may hold a line break */
static void _append_line_text(StringBuilder *sb, const char *text)
{
    for (; *text; text++)
        sb_append_char(sb, (unsigned char)*text < 0x20 || *text == 0x7f ? '?' : *text);
}

static int _append_row(StringBuilder *sb, const Row *row, size_t count)
{
    sb_appendf(sb, "%016" PRIx64 " %zu ", row->fingerprint, count);
    _append_line_text(sb, row->path);
    sb_appendf(sb, ": %s: %s", row->function, row->rule);
    if (*row->detail) sb_appendf(sb, " (%s)", row->detail);
    return sb_append(sb, "\n");
}

static bool _write_rows(FILE *fp, const Row *rows, size_t count)
{
    StringBuilder *sb = sb_create();
    if (!sb) return false;
    bool ok = sb_append(sb, HEADER FORMAT_VERSION "\n"
                        "# Known findings, hidden by --baseline. Update with --write-baseline.\n") == 0;
    for (size_t i = 0, next; ok && i < count; i = next) {
        for (next = i + 1; next < count && rows[next].fingerprint == rows[i].fingerprint; ) next++;
        ok = _append_row(sb, &rows[i], next - i) == 0;
    }
    ok = ok && fwrite(sb_to_string(sb), 1, sb_length(sb), fp) == sb_length(sb);
    sb_free(sb, NULL);
    return ok;
}

static bool _collect_rows(const AnalysisReport *report, const char *directory,
                          char **paths, Row *rows)
{
    size_t count = 0;
    for (size_t f = 0; f < report->files_count; f++) {
        paths[f] = _name_file(directory, report->files[f]->filepath);
        if (!paths[f]) return false;
        count += _add_rows(rows + count, report->files[f], paths[f]);
    }
    if (count > 1) qsort(rows, count, sizeof(Row), _compare_rows);
    return true;
}

bool baseline_can_replace(const char *path)
{
    SourceFile *file = path_is_file(path) ? source_load(path) : NULL;
    if (!file) return true;             /* saving will fail if this is a problem */
    const char *text = _skip_byte_order_mark(file->content);
    bool ok = file->content_len == 0 || strncmp(text, HEADER, strlen(HEADER)) == 0;
    source_free(file);
    return ok;
}

bool baseline_save(const AnalysisReport *report, const char *path)
{
    size_t count = _count_findings(report);
    char *directory = _directory_of(path);
    char **paths = (char **)calloc(report->files_count + 1, sizeof(char *));
    Row *rows = (Row *)calloc(count + 1, sizeof(Row));
    bool ok = directory && paths && rows && _collect_rows(report, directory, paths, rows);

    FILE *fp = ok ? fopen(path, "wb") : NULL;       /* the same bytes on every system */
    ok = fp && _write_rows(fp, rows, count);
    if (fp && fclose(fp) != 0) ok = false;

    for (size_t f = 0; paths && f < report->files_count; f++) free(paths[f]);
    free(paths);
    free(rows);
    free(directory);
    return ok;
}
