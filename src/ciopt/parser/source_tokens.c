#include "source_tokens.h"
#include <ctype.h>
#include <string.h>

bool source_is_word_char(char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

/* Length of a backslash and the line end after it, or 0. */
size_t source_line_splice(const SourceText *s, size_t i)
{
    if (i + 1 >= s->length || s->source[i] != '\\') return 0;
    if (s->source[i + 1] == '\n') return 2;
    return i + 2 < s->length && s->source[i + 1] == '\r' && s->source[i + 2] == '\n' ? 3 : 0;
}

/* End of the block or line comment starting at i, or i if there is none. A
 * line comment ends before its newline. */
size_t source_skip_comment(const SourceText *s, size_t i)
{
    if (i + 1 >= s->length || s->source[i] != '/') return i;
    if (s->source[i + 1] == '*') {
        for (i += 2; i + 1 < s->length; i++)
            if (s->source[i] == '*' && s->source[i + 1] == '/') return i + 2;
        return s->length;
    }
    if (s->source[i + 1] != '/') return i;
    while (i < s->length && s->source[i] != '\n') {
        size_t splice = source_line_splice(s, i);
        i += splice ? splice : 1;
    }
    return i;
}

/* End of the string or character starting at i. Without a closing quote it
 * ends with the line, like the apostrophe in a skipped `don't`. */
size_t source_skip_quoted(const SourceText *s, size_t i)
{
    char quote = s->source[i++];
    while (i < s->length && s->source[i] != '\n') {
        size_t splice = source_line_splice(s, i);
        if (splice) i += splice;
        else if (s->source[i] == '\\' && i + 1 < s->length) i += 2;
        else if (s->source[i++] == quote) break;
    }
    return i;
}

static size_t _skip_directive(const SourceText *s, size_t i)
{
    while (i < s->length && s->source[i] != '\n') {
        size_t next = source_line_splice(s, i);
        if (next) i += next;
        else if ((next = source_skip_comment(s, i)) != i) i = next;
        else if (s->source[i] == '"' || s->source[i] == '\'') i = source_skip_quoted(s, i);
        else i++;
    }
    return i;
}

static size_t _skip_word(const SourceText *s, size_t i)
{
    bool number = isdigit((unsigned char)s->source[i]);
    while (i < s->length && (source_is_word_char(s->source[i]) ||
                             (number && s->source[i] == '\'' && i + 1 < s->length &&
                              source_is_word_char(s->source[i + 1]))))
        i++;
    return i;
}

/* The first token at or after i. */
Token source_token_at(const SourceText *s, size_t i)
{
    bool line_start = i == 0;
    while (i < s->length) {
        size_t next = source_line_splice(s, i);
        if (next) {
            i += next;
        } else if (isspace((unsigned char)s->source[i])) {
            if (s->source[i++] == '\n') line_start = true;
        } else if ((next = source_skip_comment(s, i)) != i) {
            i = next;
        } else {
            break;
        }
    }
    if (i >= s->length) return (Token){ TOKEN_END, s->length, s->length };
    char c = s->source[i];
    if (source_is_word_char(c)) return (Token){ TOKEN_WORD, i, _skip_word(s, i) };
    if (c == '"' || c == '\'') return (Token){ TOKEN_QUOTED, i, source_skip_quoted(s, i) };
    if (c == '#' && line_start) return (Token){ TOKEN_DIRECTIVE, i, _skip_directive(s, i) };
    return (Token){ c == '#' || c == '\0' ? '?' : c, i, i + 1 };
}
