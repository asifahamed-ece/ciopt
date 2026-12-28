#include "suppression.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define BLANKS " \t\r\v\f"

typedef struct {
    int line;           /* the line whose findings are silenced */
    char rule[48];      /* longer names cannot match any rule */
} Marker;

struct Suppressions {
    Marker *markers;    /* sorted by line, then rule */
    size_t count;
    size_t capacity;
};

/*============================================================================
 * Reading the source. A backslash at the end of a line joins it to the next
 * one, inside comments and strings too, so every read goes through _peek.
 *============================================================================*/

typedef struct {
    const char *text;
    size_t length;
    size_t pos;
    int line;
} Cursor;

/* The next character, or -1 at the end */
static int _peek(Cursor *c)
{
    for (;;) {
        size_t left = c->length - c->pos;
        const char *p = c->text + c->pos;
        if (left >= 2 && p[0] == '\\' && p[1] == '\n') c->pos += 2;
        else if (left >= 3 && p[0] == '\\' && p[1] == '\r' && p[2] == '\n') c->pos += 3;
        else return left ? (unsigned char)*p : -1;
        c->line++;
    }
}

static int _next(Cursor *c)
{
    int ch = _peek(c);
    if (ch != -1) c->pos++;
    if (ch == '\n') c->line++;
    return ch;
}

static void _skip(Cursor *c, const char *set)
{
    for (int ch = _peek(c); ch > 0 && strchr(set, ch); ch = _peek(c)) _next(c);
}

/* Skip the rest of a string or character literal. One that is not closed ends
 * with its line. */
static void _skip_literal(Cursor *c, int quote)
{
    for (int ch = _peek(c); ch != -1 && ch != '\n'; ch = _peek(c)) {
        _next(c);
        if (ch == quote) return;
        if (ch == '\\' && _peek(c) != '\n') _next(c);
    }
}

static bool _is_word_char(int ch)
{
    return ch == '_' || ch == '$' || ch >= 0x80 || (ch > 0 && isalnum(ch));
}

/* Skip the rest of a name or number, with the separators in 1'000. The quote
 * in L'a' is left, since it starts a literal. */
static void _skip_word(Cursor *c, int first)
{
    for (;;) {
        Cursor ahead = *c;
        int ch = _next(&ahead);
        if (ch == '\'' && isdigit(first)) ch = _next(&ahead);
        if (!_is_word_char(ch)) return;
        *c = ahead;
    }
}

/* Read a name with '-' turned into '_'. It ends before "--", which starts a
 * reason. A name that does not fit is read as empty. */
static void _read_name(Cursor *c, char *out, size_t size)
{
    size_t length = 0;
    for (int ch = _peek(c); ch == '-' || ch == '_' || (ch > 0 && isalnum(ch)); ch = _peek(c)) {
        Cursor ahead = *c;
        _next(&ahead);
        if (ch == '-' && _peek(&ahead) == '-') break;
        *c = ahead;
        if (length < size) out[length++] = (char)(ch == '-' ? '_' : ch);
    }
    out[length < size ? length : 0] = '\0';
}

/*============================================================================
 * Collecting markers
 *============================================================================*/

typedef struct {
    Suppressions *found;
    size_t placed;      /* markers before this one know their line */
    int code_line;      /* last line with code so far */
    int used_line;      /* last line with code or a comment so far */
    bool failed;        /* out of memory */
} Reader;

static void _add_marker(Reader *r, const char *rule)
{
    Suppressions *s = r->found;
    if (s->count == s->capacity) {
        size_t capacity = s->capacity ? s->capacity * 2 : 16;
        Marker *grown = (Marker *)realloc(s->markers, capacity * sizeof(Marker));
        if (!grown) {
            r->failed = true;
            return;
        }
        s->markers = grown;
        s->capacity = capacity;
    }
    Marker *marker = &s->markers[s->count++];
    marker->line = 0;
    strcpy(marker->rule, rule);
}

/* Markers still waiting for code belong to this line */
static void _found_code(Reader *r, int line)
{
    r->code_line = r->used_line = line;
    while (r->placed < r->found->count) r->found->markers[r->placed++].line = line;
}

/* Read `ciopt-ignore: rule, rule` if the comment line at c starts with it */
static void _read_marker(Reader *r, Cursor c, const char *decoration)
{
    char name[sizeof(((Marker *)0)->rule)];
    _skip(&c, decoration);
    _skip(&c, BLANKS);
    int line = c.line;
    _read_name(&c, name, sizeof(name));
    _skip(&c, BLANKS);
    if (strcmp(name, "ciopt_ignore") != 0 || _next(&c) != ':') return;

    do {
        _skip(&c, BLANKS);
        _read_name(&c, name, sizeof(name));
        if (name[0]) _add_marker(r, name);
        _skip(&c, BLANKS);
    } while (_peek(&c) == ',' && _next(&c));

    if (r->code_line == line) _found_code(r, line);
}

/* Markers do not reach across a blank line */
static void _end_line(Reader *r, int line)
{
    if (r->used_line < line) r->found->count = r->placed;
}

static void _read_line_comment(Reader *r, Cursor *c)
{
    _read_marker(r, *c, "/!<");
    while (_peek(c) != -1 && _peek(c) != '\n') _next(c);
}

static void _read_block_comment(Reader *r, Cursor *c)
{
    _read_marker(r, *c, "*!<");
    for (int ch = _next(c); ch != -1; ch = _next(c)) {
        if (ch == '*' && _peek(c) == '/') {
            _next(c);
            return;
        }
        if (ch == '\n') {
            Cursor start = *c;
            _skip(&start, BLANKS);
            _read_marker(r, start, "*");
        }
    }
}

static void _read_source(Reader *r, Cursor *c)
{
    for (int ch = _next(c); ch != -1; ch = _next(c)) {
        int line = c->line;
        if (ch == '\n') {
            _end_line(r, line - 1);
        } else if (ch == '/' && _peek(c) == '/') {
            _next(c);
            _read_line_comment(r, c);
            r->used_line = c->line;
        } else if (ch == '/' && _peek(c) == '*') {
            _next(c);
            _read_block_comment(r, c);
            r->used_line = c->line;
        } else if (!strchr(BLANKS, ch)) {
            _found_code(r, line);
            if (ch == '"' || ch == '\'') _skip_literal(c, ch);
            else if (_is_word_char(ch)) _skip_word(c, ch);
            else continue;
            _found_code(r, c->line);
        }
    }
}

static int _compare_markers(const void *a, const void *b)
{
    const Marker *x = (const Marker *)a, *y = (const Marker *)b;
    if (x->line != y->line) return x->line < y->line ? -1 : 1;
    return strcmp(x->rule, y->rule);
}

Suppressions *suppressions_read(const char *source, size_t length)
{
    Suppressions *s = (Suppressions *)calloc(1, sizeof(Suppressions));
    if (!s || !source) return s;

    Cursor cursor = { source, length, 0, 1 };
    if (length >= 3 && memcmp(source, "\xef\xbb\xbf", 3) == 0) cursor.pos = 3;

    Reader reader = { s, 0, 0, 0, false };
    _read_source(&reader, &cursor);
    if (reader.failed) {
        suppressions_free(s);
        return NULL;
    }
    s->count = reader.placed;       /* the rest have no code below them */
    if (s->count > 1) qsort(s->markers, s->count, sizeof(Marker), _compare_markers);
    return s;
}

void suppressions_free(Suppressions *s)
{
    if (!s) return;
    free(s->markers);
    free(s);
}

/*============================================================================
 * Removing findings
 *============================================================================*/

typedef struct {
    const Suppressions *suppressions;
    const AnalysisConfig *config;
} Filter;

static bool _is_silenced(const Filter *filter, const char *rule, int line)
{
    if (!rule) return false;
    if (filter->config && config_rule_disabled(filter->config, rule)) return true;

    const Suppressions *s = filter->suppressions;
    Marker key = { line, "" };
    if (!s || s->count == 0 || strlen(rule) >= sizeof(key.rule)) return false;
    strcpy(key.rule, rule);
    return bsearch(&key, s->markers, s->count, sizeof(Marker), _compare_markers) != NULL;
}

static bool _pattern_silenced(const AntiPattern *pattern, void *ctx)
{
    return _is_silenced((const Filter *)ctx, pattern->name, pattern->lineno);
}

static bool _dead_code_silenced(const DeadCodeItem *item, void *ctx)
{
    return _is_silenced((const Filter *)ctx, item->kind, item->lineno);
}

void suppressions_apply(const Suppressions *s, const AnalysisConfig *config,
                        PatternAnalysis *patterns, DeadCodeAnalysis *dead_code)
{
    Filter filter = { s, config };
    pattern_analysis_remove_if(patterns, _pattern_silenced, &filter);
    dead_code_analysis_remove_if(dead_code, _dead_code_silenced, &filter);
}
