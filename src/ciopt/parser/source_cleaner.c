#include "source_cleaner.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* An annotation and its arguments are short. The limit keeps input such as
 * thousands of unclosed parentheses from being scanned again and again. */
#define MAX_LOOKAHEAD 256

/* Annotations that are macros, and what is worth remembering of them */
static const struct {
    const char *name;
    unsigned kinds;
} _annotations[] = {
    /* CMSIS */
    { "__IO", MARK_VOLATILE }, { "__I", MARK_VOLATILE }, { "__O", MARK_VOLATILE },
    { "__IM", MARK_VOLATILE }, { "__OM", MARK_VOLATILE }, { "__IOM", MARK_VOLATILE },
    { "__STATIC_INLINE", MARK_STATIC }, { "__STATIC_FORCEINLINE", MARK_STATIC },
    { "__WEAK", 0 }, { "__weak", 0 }, { "__PACKED", 0 }, { "__packed", 0 },
    { "__RAM_FUNC", 0 }, { "__ramfunc", 0 }, { "FASTRUN", 0 },
    /* ESP */
    { "IRAM_ATTR", 0 }, { "DRAM_ATTR", 0 }, { "ICACHE_RAM_ATTR", 0 },
    { "EXT_RAM_ATTR", 0 }, { "RTC_DATA_ATTR", 0 }, { "RTC_IRAM_ATTR", 0 },
    { "RTC_NOINIT_ATTR", 0 }, { "NOINIT_ATTR", 0 }, { "DMA_ATTR", 0 },
    { "WORD_ALIGNED_ATTR", 0 },
    /* Linux */
    { "__init", 0 }, { "__exit", 0 }, { "__initdata", 0 }, { "__exitdata", 0 },
    { "__user", 0 }, { "__iomem", 0 }, { "__force", 0 }, { "__always_inline", 0 },
    { "__must_check", 0 }, { "__cold", 0 }, { "__percpu", 0 },
};

static bool _is_word_char(char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

/* Overwrite from start up to end, keeping the line structure. */
static void _blank(char *source, size_t start, size_t end)
{
    for (size_t i = start; i < end; i++)
        if (source[i] != '\n' && source[i] != '\r') source[i] = ' ';
}

/* =========================================================================
 * C++ sections: `#ifdef __cplusplus` up to its #else or #endif
 * ========================================================================= */

/* The directive on a line ("if", "endif", ...) copied to word, and the text
 * after it, or NULL if the line is not a directive. */
static const char *_directive(const char *line, size_t len, char word[16], size_t *rest_len)
{
    size_t i = 0, n = 0;
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
    if (i == len || line[i] != '#') return NULL;
    i++;
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
    while (i < len && _is_word_char(line[i]) && n < 15) word[n++] = line[i++];
    word[n] = '\0';
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
    *rest_len = len - i;
    return line + i;
}

static bool _tests_cplusplus(const char *word, const char *rest, size_t len)
{
    static const char *forms[] = { "defined(__cplusplus)", "defined (__cplusplus)", "defined __cplusplus" };
    if (strcmp(word, "ifdef") == 0) return len >= 11 && memcmp(rest, "__cplusplus", 11) == 0;
    if (strcmp(word, "if") != 0) return false;
    for (size_t i = 0; i < sizeof(forms) / sizeof(forms[0]); i++)
        if (len >= strlen(forms[i]) && memcmp(rest, forms[i], strlen(forms[i])) == 0) return true;
    return false;
}

static void _blank_cplusplus(char *source, size_t length)
{
    int depth = 0;          /* #if nesting inside a C++ block, 0 when outside */
    bool hidden = false;    /* in the C++ half, as opposed to its #else */
    for (size_t start = 0; start < length;) {
        const char *newline = (const char *)memchr(source + start, '\n', length - start);
        size_t len = newline ? (size_t)(newline - (source + start)) : length - start;
        char *line = source + start;
        char word[16];
        size_t rest_len = 0;
        const char *rest = _directive(line, len, word, &rest_len);
        bool blank = hidden;
        if (rest && depth == 0) {
            if (_tests_cplusplus(word, rest, rest_len)) { depth = 1; hidden = blank = true; }
        } else if (rest) {
            if (strncmp(word, "if", 2) == 0) depth++;
            else if (strcmp(word, "endif") == 0 && --depth == 0) { hidden = false; blank = true; }
            else if (depth == 1 && strncmp(word, "el", 2) == 0) { hidden = false; blank = true; }
        }
        if (blank) _blank(source, start, start + len);
        start += len + 1;
    }
}

/* =========================================================================
 * Tokens
 * ========================================================================= */

/* Token kinds; any other punctuation is its own character */
enum { TOKEN_END = 0, TOKEN_WORD = 'w', TOKEN_QUOTED = '"', TOKEN_DIRECTIVE = '#' };

typedef struct {
    int kind;
    size_t start, end;
} Token;

typedef struct {
    char *source;
    size_t length;
    size_t position;        /* where the next token is looked for */
    int previous;           /* kind of the last token that was not blanked */
    unsigned pending;       /* marks for the next token */
} Scanner;

/* Length of a backslash and the line end after it, or 0. */
static size_t _line_splice(const Scanner *s, size_t i)
{
    if (i + 1 >= s->length || s->source[i] != '\\') return 0;
    if (s->source[i + 1] == '\n') return 2;
    return i + 2 < s->length && s->source[i + 1] == '\r' && s->source[i + 2] == '\n' ? 3 : 0;
}

/* End of the block or line comment starting at i, or i if there is none. A
 * line comment ends before its newline. */
static size_t _skip_comment(const Scanner *s, size_t i)
{
    if (i + 1 >= s->length || s->source[i] != '/') return i;
    if (s->source[i + 1] == '*') {
        for (i += 2; i + 1 < s->length; i++)
            if (s->source[i] == '*' && s->source[i + 1] == '/') return i + 2;
        return s->length;
    }
    if (s->source[i + 1] != '/') return i;
    while (i < s->length && s->source[i] != '\n') {
        size_t splice = _line_splice(s, i);
        i += splice ? splice : 1;
    }
    return i;
}

/* End of the string or character starting at i. Without a closing quote it
 * ends with the line, like the apostrophe in a skipped `don't`. */
static size_t _skip_quoted(const Scanner *s, size_t i)
{
    char quote = s->source[i++];
    while (i < s->length && s->source[i] != '\n') {
        size_t splice = _line_splice(s, i);
        if (splice) i += splice;
        else if (s->source[i] == '\\' && i + 1 < s->length) i += 2;
        else if (s->source[i++] == quote) break;
    }
    return i;
}

static size_t _skip_directive(const Scanner *s, size_t i)
{
    while (i < s->length && s->source[i] != '\n') {
        size_t next = _line_splice(s, i);
        if (next) i += next;
        else if ((next = _skip_comment(s, i)) != i) i = next;
        else if (s->source[i] == '"' || s->source[i] == '\'') i = _skip_quoted(s, i);
        else i++;
    }
    return i;
}

static size_t _skip_word(const Scanner *s, size_t i)
{
    bool number = isdigit((unsigned char)s->source[i]);
    while (i < s->length && (_is_word_char(s->source[i]) ||
                             (number && s->source[i] == '\'' && i + 1 < s->length &&
                              _is_word_char(s->source[i + 1]))))
        i++;
    return i;
}

/* The first token at or after i. */
static Token _token_at(const Scanner *s, size_t i)
{
    bool line_start = i == 0;
    while (i < s->length) {
        size_t next = _line_splice(s, i);
        if (next) {
            i += next;
        } else if (isspace((unsigned char)s->source[i])) {
            if (s->source[i++] == '\n') line_start = true;
        } else if ((next = _skip_comment(s, i)) != i) {
            i = next;
        } else {
            break;
        }
    }
    if (i >= s->length) return (Token){ TOKEN_END, s->length, s->length };
    char c = s->source[i];
    if (_is_word_char(c)) return (Token){ TOKEN_WORD, i, _skip_word(s, i) };
    if (c == '"' || c == '\'') return (Token){ TOKEN_QUOTED, i, _skip_quoted(s, i) };
    if (c == '#' && line_start) return (Token){ TOKEN_DIRECTIVE, i, _skip_directive(s, i) };
    return (Token){ c == '#' || c == '\0' ? '?' : c, i, i + 1 };
}

static bool _token_is(const Scanner *s, Token token, const char *word)
{
    size_t len = token.end - token.start;
    return token.kind == TOKEN_WORD && strncmp(word, s->source + token.start, len) == 0 &&
           word[len] == '\0';
}

static bool _token_in(const Scanner *s, Token token, const char *const *words, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (_token_is(s, token, words[i])) return true;
    return false;
}

/* =========================================================================
 * Annotations
 * ========================================================================= */

/* The parenthesis that closes open, or a TOKEN_END token. */
static Token _closing_paren(const Scanner *s, Token open)
{
    Token token = open;
    int depth = 1;
    for (int i = 0; i < MAX_LOOKAHEAD; i++) {
        token = _token_at(s, token.end);
        if (token.kind == '(') depth++;
        else if (token.kind == ')' && --depth == 0) return token;
        else if (token.kind == TOKEN_END || token.kind == TOKEN_DIRECTIVE) break;
    }
    return (Token){ TOKEN_END, s->length, s->length };
}

/* Whether a type, a name and an opening parenthesis follow. Only then is
 * `__irq` an annotation instead of the name of something. */
static bool _function_header_at(const Scanner *s, size_t position)
{
    bool any = false;
    for (int i = 0; i < MAX_LOOKAHEAD; i++) {
        Token token = _token_at(s, position);
        if (token.kind == TOKEN_WORD) any = true;
        else if (token.kind != '*') return token.kind == '(' && any;
        position = token.end;
    }
    return false;
}

/* `__irq`, `__interrupt` and `__interrupt(priority)` before a function */
static bool _take_interrupt_keyword(Scanner *s, Token word)
{
    bool with_arguments = _token_is(s, word, "__interrupt");
    if (!with_arguments && !_token_is(s, word, "__irq")) return false;
    size_t end = word.end;
    Token next = _token_at(s, end);
    if (with_arguments && next.kind == '(') {
        Token close = _closing_paren(s, next);
        if (close.kind == TOKEN_END) return false;
        end = close.end;
    }
    if (!_function_header_at(s, end)) return false;
    _blank(s->source, word.start, end);
    s->position = end;
    s->pending |= MARK_ISR;
    return true;
}

/* `ISR(vector, options...) {`. The parser understands `ISR(vector) {`, so only
 * the options are blanked. */
static bool _take_isr_macro(Scanner *s, Token word)
{
    if (!_token_is(s, word, "ISR") && !_token_is(s, word, "SIGNAL")) return false;
    /* `void ISR(int x) {` defines a function of that name */
    if (s->previous == TOKEN_WORD || s->previous == '*') return false;
    Token open = _token_at(s, word.end);
    if (open.kind != '(') return false;
    Token vector = _token_at(s, open.end);
    if (vector.kind != TOKEN_WORD) return false;
    Token options = _token_at(s, vector.end);
    if (options.kind != ',' && options.kind != ')') return false;
    Token close = options.kind == ')' ? options : _closing_paren(s, open);
    if (close.kind == TOKEN_END || _token_at(s, close.end).kind != '{') return false;
    _blank(s->source, options.start, close.start);
    s->position = close.end;
    s->previous = ')';
    s->pending |= MARK_ISR;
    return true;
}

/* `__attribute__((interrupt))`. The parser understands it, so it stays. */
static bool _take_attribute(Scanner *s, Token word)
{
    static const char *const names[] = {
        "interrupt", "__interrupt__", "isr", "__isr__", "signal", "__signal__",
    };
    if (!_token_is(s, word, "__attribute__") && !_token_is(s, word, "__attribute")) return false;
    Token token = _token_at(s, word.end);
    if (token.kind != '(') return false;
    Token close = _closing_paren(s, token);
    if (close.kind == TOKEN_END) return false;
    int depth = 1;
    while (token.start < close.start) {
        int before = token.kind;
        token = _token_at(s, token.end);
        if (token.kind == '(') depth++;
        else if (token.kind == ')') depth--;
        else if (depth == 2 && (before == '(' || before == ',') &&
                 _token_in(s, token, names, sizeof(names) / sizeof(names[0]))) {
            s->position = close.end;
            s->previous = ')';
            s->pending |= MARK_ISR;
            return true;
        }
    }
    return false;
}

static bool _take_annotation(Scanner *s, Token word)
{
    for (size_t i = 0; i < sizeof(_annotations) / sizeof(_annotations[0]); i++) {
        if (!_token_is(s, word, _annotations[i].name)) continue;
        _blank(s->source, word.start, word.end);
        s->position = word.end;
        s->pending |= _annotations[i].kinds;
        return true;
    }
    return false;
}

static void _add_mark(SourceMarks *marks, size_t position, unsigned kinds)
{
    if (marks->count == marks->capacity) {
        size_t capacity = marks->capacity ? marks->capacity * 2 : 32;
        SourceMark *grown = (SourceMark *)realloc(marks->items, capacity * sizeof(SourceMark));
        if (!grown) return;
        marks->items = grown;
        marks->capacity = capacity;
    }
    marks->items[marks->count++] = (SourceMark){ (uint32_t)position, kinds };
}

static void _clean_annotations(char *source, size_t length, SourceMarks *marks)
{
    Scanner s = { .source = source, .length = length };
    for (;;) {
        Token token = _token_at(&s, s.position);
        if (token.kind == TOKEN_END) return;
        if (token.kind == TOKEN_DIRECTIVE) {
            s.position = token.end;
            s.previous = TOKEN_DIRECTIVE;
            continue;
        }
        if (token.kind == TOKEN_WORD &&
            (_take_annotation(&s, token) || _take_interrupt_keyword(&s, token)))
            continue;
        if (s.pending) _add_mark(marks, token.start, s.pending);
        s.pending = 0;
        if (token.kind == TOKEN_WORD &&
            (_take_isr_macro(&s, token) || _take_attribute(&s, token)))
            continue;
        if (_token_is(&s, token, "__ASM")) memcpy(source + token.start, "__asm", 5);
        s.position = token.end;
        s.previous = token.kind;
    }
}

void source_clean(char *source, size_t length, SourceMarks *marks)
{
    _blank_cplusplus(source, length);
    _clean_annotations(source, length, marks);
}

unsigned source_marks_between(const SourceMarks *marks, uint32_t first, uint32_t last)
{
    size_t low = 0, high = marks->count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (marks->items[middle].position < first) low = middle + 1;
        else high = middle;
    }
    unsigned kinds = 0;
    for (; low < marks->count && marks->items[low].position <= last; low++)
        kinds |= marks->items[low].kinds;
    return kinds;
}

void source_marks_free(SourceMarks *marks)
{
    free(marks->items);
    memset(marks, 0, sizeof(*marks));
}
