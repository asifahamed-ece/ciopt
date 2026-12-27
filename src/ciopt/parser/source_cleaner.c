#include "source_cleaner.h"
#include "source_tokens.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* An annotation and its arguments are short. The limit keeps input such as
 * thousands of unclosed parentheses from being scanned again and again. */
#define MAX_LOOKAHEAD 256

/* Annotations that are macros, and what is worth remembering of them. Some
 * of the names may well be used for something else. */
static const struct Annotation {
    const char *name;
    unsigned kinds;
    bool ambiguous;         /* blank only where an annotation can stand */
} _annotations[] = {
    /* CMSIS */
    { "__IO", MARK_VOLATILE, false }, { "__I", MARK_VOLATILE, false },
    { "__O", MARK_VOLATILE, false }, { "__IM", MARK_VOLATILE, false },
    { "__OM", MARK_VOLATILE, false }, { "__IOM", MARK_VOLATILE, false },
    { "__STATIC_INLINE", MARK_STATIC, false }, { "__STATIC_FORCEINLINE", MARK_STATIC, false },
    { "__WEAK", 0, false }, { "__weak", 0, false }, { "__PACKED", 0, false },
    { "__packed", 0, false }, { "__RAM_FUNC", 0, false }, { "__ramfunc", 0, true },
    { "FASTRUN", 0, true },
    { "__NO_RETURN", MARK_NORETURN, true },
    /* ESP */
    { "IRAM_ATTR", 0, false }, { "DRAM_ATTR", 0, false }, { "ICACHE_RAM_ATTR", 0, false },
    { "EXT_RAM_ATTR", 0, true }, { "RTC_DATA_ATTR", 0, true }, { "RTC_IRAM_ATTR", 0, true },
    { "RTC_NOINIT_ATTR", 0, true }, { "NOINIT_ATTR", 0, true }, { "DMA_ATTR", 0, true },
    { "WORD_ALIGNED_ATTR", 0, true },
    /* Linux */
    { "__init", 0, false }, { "__exit", 0, false }, { "__initdata", 0, false },
    { "__exitdata", 0, false }, { "__user", 0, false }, { "__iomem", 0, false },
    { "__force", 0, false }, { "__always_inline", 0, false }, { "__must_check", 0, false },
    { "__cold", 0, false }, { "__percpu", 0, false },
};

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
    while (i < len && source_is_word_char(line[i]) && n < 15) word[n++] = line[i++];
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
 * Annotations
 * ========================================================================= */

typedef struct {
    SourceText text;
    char *writable;         /* the same text */
    size_t position;        /* where the next token is looked for */
    unsigned pending;       /* marks for the next token */
    Token last, before;     /* the last two tokens that were not blanked */
    int depth;              /* of parentheses */
    bool in_params;         /* the outer parentheses hold the parameters of a declaration */
    bool in_pointer;        /* or the `*name` of a function pointer */
    bool after_params;      /* only annotations since those parameters */
} Scanner;

static Token _token_at(const Scanner *s, size_t position)
{
    return source_token_at(&s->text, position);
}

static bool _token_is(const Scanner *s, Token token, const char *word)
{
    size_t len = token.end - token.start;
    return token.kind == TOKEN_WORD && strncmp(word, s->text.source + token.start, len) == 0 &&
           word[len] == '\0';
}

static bool _token_in(const Scanner *s, Token token, const char *const *words, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (_token_is(s, token, words[i])) return true;
    return false;
}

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
    return (Token){ TOKEN_END, s->text.length, s->text.length };
}

static const struct Annotation *_find_annotation(const Scanner *s, Token word)
{
    for (size_t i = 0; i < sizeof(_annotations) / sizeof(_annotations[0]); i++)
        if (_token_is(s, word, _annotations[i].name)) return &_annotations[i];
    return NULL;
}

/* The first token at or after position that is no annotation. */
static Token _token_after_annotations(const Scanner *s, size_t position)
{
    static const char *const with_arguments[] = { "__interrupt", "__attribute__", "__attribute" };
    Token token = _token_at(s, position);
    for (int i = 0; i < 16; i++) {
        bool arguments = _token_in(s, token, with_arguments, 3);
        if (!arguments && !_token_is(s, token, "__irq") && !_find_annotation(s, token)) break;
        token = _token_at(s, token.end);
        if (!arguments || token.kind != '(') continue;
        token = _closing_paren(s, token);
        if (token.kind != TOKEN_END) token = _token_at(s, token.end);
    }
    return token;
}

/* Words that no declaration contains, so what follows is ordinary code */
static bool _is_statement_word(const Scanner *s, Token token)
{
    static const char *const words[] = {
        "if", "else", "for", "while", "do", "switch", "case", "return", "goto", "sizeof",
    };
    return _token_in(s, token, words, sizeof(words) / sizeof(words[0]));
}

static bool _is_storage_word(const Scanner *s, Token token)
{
    static const char *const words[] = { "static", "extern", "inline" };
    return _token_in(s, token, words, sizeof(words) / sizeof(words[0]));
}

/* Words after which a declaration still needs a type or tag */
static bool _is_incomplete_type(const Scanner *s, Token token)
{
    static const char *const words[] = {
        "const", "volatile", "register", "typedef", "struct", "union", "enum",
    };
    return _is_storage_word(s, token) || _token_in(s, token, words, sizeof(words) / sizeof(words[0]));
}

static bool _is_type_word(const Scanner *s, Token token)
{
    static const char *const words[] = {
        "void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool",
    };
    return _is_incomplete_type(s, token) || _token_in(s, token, words, sizeof(words) / sizeof(words[0]));
}

static bool _is_plain_word(const Scanner *s, Token token)
{
    return token.kind == TOKEN_WORD && !_is_statement_word(s, token);
}

/* Whether the last two tokens are `type name` in front of a parenthesis. */
static bool _names_function(const Scanner *s)
{
    return _is_plain_word(s, s->last) && (s->before.kind == '*' || _is_plain_word(s, s->before));
}

/* Whether the last two tokens end in a declared variable: `int x`, `*x`, `, x`.
 * In `static uint8_t` or `unsigned int` the name is still to come. */
static bool _names_variable(const Scanner *s)
{
    if (s->depth > 0 || !_is_plain_word(s, s->last) || _is_type_word(s, s->last)) return false;
    return s->before.kind == '*' || s->before.kind == ',' ||
           (_is_plain_word(s, s->before) && !_is_incomplete_type(s, s->before));
}

/* Whether a declaration can start or go on after the last token. */
static bool _can_declare(const Scanner *s)
{
    if (s->last.kind == TOKEN_WORD) return !_is_statement_word(s, s->last);
    return s->last.kind == TOKEN_END || strchr("#;{}*)]\"", s->last.kind) != NULL;
}

/* Whether what follows position ends a function header: a body, or in a
 * prototype `;` or `,`. The latter also end `if (x) __interrupt(1);`. */
static bool _header_ends_at(const Scanner *s, size_t position)
{
    int next = _token_after_annotations(s, position).kind;
    if (next == '{') return s->last.kind == ')';
    return (next == ';' || next == ',') && s->after_params;
}

/* Whether a type, a name and an opening parenthesis follow. */
static bool _function_header_at(const Scanner *s, size_t position)
{
    if (s->depth > 0 || !_can_declare(s)) return false;
    for (int i = 0; i < MAX_LOOKAHEAD; i++) {
        Token token = _token_at(s, position);
        if (token.kind != TOKEN_WORD && (i == 0 || token.kind != '*'))
            return token.kind == '(' && i > 0;
        position = token.end;
    }
    return false;
}

/* `__irq`, `__interrupt` and `__interrupt(number)` before or after the header
 * of a function. Anywhere else they are ordinary names. */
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
    if (!_function_header_at(s, end) && !_header_ends_at(s, end)) return false;
    _blank(s->writable, word.start, end);
    s->position = end;
    s->pending |= MARK_ISR;
    return true;
}

/* `ISR(vector, options...) {`. The parser understands `ISR(vector) {`, so only
 * the options and annotations are blanked. */
static bool _take_isr_macro(Scanner *s, Token word)
{
    if (!_token_is(s, word, "ISR") && !_token_is(s, word, "SIGNAL")) return false;
    /* `void ISR(int x) {` defines a function of that name */
    if (s->last.kind == '*') return false;
    if (s->last.kind == TOKEN_WORD && !_is_storage_word(s, s->last)) return false;
    Token open = _token_at(s, word.end);
    if (open.kind != '(') return false;
    Token vector = _token_at(s, open.end);
    if (vector.kind != TOKEN_WORD || _token_is(s, vector, "void")) return false;
    Token options = _token_at(s, vector.end);
    if (options.kind != ',' && options.kind != ')') return false;
    Token close = options.kind == ')' ? options : _closing_paren(s, open);
    if (close.kind == TOKEN_END) return false;
    Token body = _token_after_annotations(s, close.end);
    if (body.kind != '{') return false;
    _blank(s->writable, options.start, close.start);
    _blank(s->writable, close.end, body.start);
    s->position = body.start;
    s->pending |= MARK_ISR;
    return true;
}

/* `__attribute__((interrupt))` and `((noreturn))`. The parser understands them,
 * so they stay. */
static bool _take_attribute(Scanner *s, Token word)
{
    static const char *const interrupt[] = {
        "interrupt", "__interrupt__", "isr", "__isr__", "signal", "__signal__",
    };
    static const char *const noreturn[] = { "noreturn", "__noreturn__" };
    if (!_token_is(s, word, "__attribute__") && !_token_is(s, word, "__attribute")) return false;
    Token token = _token_at(s, word.end);
    if (token.kind != '(') return false;
    Token close = _closing_paren(s, token);
    if (close.kind == TOKEN_END) return false;
    unsigned kinds = 0;
    int depth = 1;
    while (token.start < close.start) {
        int before = token.kind;
        token = _token_at(s, token.end);
        if (token.kind == '(') depth++;
        else if (token.kind == ')') depth--;
        if (depth != 2 || (before != '(' && before != ',')) continue;
        if (_token_in(s, token, interrupt, sizeof(interrupt) / sizeof(interrupt[0]))) kinds |= MARK_ISR;
        if (_token_in(s, token, noreturn, 2)) kinds |= MARK_NORETURN;
    }
    if (!kinds) return false;
    s->position = close.end;
    s->last = close;
    s->pending |= kinds;
    return true;
}

/* Whether an ambiguous name stands where only an annotation can. */
static bool _is_annotation(const Scanner *s, Token word)
{
    Token next = _token_after_annotations(s, word.end);
    bool after_type = _is_plain_word(s, s->last) && !_is_incomplete_type(s, s->last);
    switch (next.kind) {
        case TOKEN_WORD:
            return _can_declare(s) || s->last.kind == '(' || s->last.kind == ',';
        case '*':
            return after_type;
        case '(':           /* void FASTRUN (*pointer)(void) */
            if (!after_type || _token_at(s, next.end).kind != '*') return false;
            next = _closing_paren(s, next);
            return next.kind == ')' && _token_at(s, next.end).kind == '(';
        case '{':
            return s->last.kind == ')';
        case ';': case ',': case '=':
            return s->after_params || s->last.kind == ']' || _names_variable(s);
        default:
            return false;
    }
}

static bool _take_annotation(Scanner *s, Token word)
{
    const struct Annotation *annotation = _find_annotation(s, word);
    if (!annotation || (annotation->ambiguous && !_is_annotation(s, word))) return false;
    _blank(s->writable, word.start, word.end);
    s->position = word.end;
    s->pending |= annotation->kinds;
    return true;
}

/* Keep track of where in a declaration the scanner is. */
static void _pass_token(Scanner *s, Token token)
{
    static const char *const attribute[] = { "__attribute__", "__attribute" };
    if (token.kind == '(') {
        if (s->depth++ == 0) {
            if (!_token_in(s, s->last, attribute, 2)) {
                bool pointer = _is_plain_word(s, s->last) && _token_at(s, token.end).kind == '*';
                s->in_params = _names_function(s) || (s->last.kind == ')' && s->in_pointer);
                s->in_pointer = pointer;
            } else {
                s->in_params = s->after_params;
            }
            s->after_params = false;
        }
    } else if (token.kind == ')') {
        if (s->depth > 0) s->depth--;
        s->after_params = s->depth == 0 && s->in_params;
    } else if (token.kind == ';' || token.kind == '{' || token.kind == '}') {
        s->depth = 0;
        s->in_params = s->in_pointer = s->after_params = false;
    } else if (!_token_in(s, token, attribute, 2)) {
        s->after_params = false;
    }
    s->before = s->last;
    s->last = token;
    s->position = token.end;
}

static void _add_mark(SourceMarks *marks, size_t position, unsigned kinds)
{
    if (marks->count == marks->capacity) {
        size_t capacity = marks->capacity ? marks->capacity * 2 : 32;
        SourceMark *grown = (SourceMark *)realloc(marks->items, capacity * sizeof(SourceMark));
        if (!grown) { marks->failed = true; return; }
        marks->items = grown;
        marks->capacity = capacity;
    }
    marks->items[marks->count++] = (SourceMark){ (uint32_t)position, kinds };
}

static void _clean_annotations(char *source, size_t length, SourceMarks *marks)
{
    Scanner s = { .text = { source, length }, .writable = source };
    for (;;) {
        Token token = _token_at(&s, s.position);
        if (token.kind == TOKEN_END) return;
        if (token.kind == TOKEN_DIRECTIVE) {
            s.position = token.end;
            s.last = token;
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
        _pass_token(&s, token);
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
