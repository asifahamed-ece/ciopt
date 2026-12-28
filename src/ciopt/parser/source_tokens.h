#ifndef CIOPT_SOURCE_TOKENS_H
#define CIOPT_SOURCE_TOKENS_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* C source split into rough tokens, for what is done to the text before or
 * beside the parser. Nothing reads past the length. */
typedef struct {
    const char *source;
    size_t length;
} SourceText;

/* Token kinds; any other punctuation is its own character */
enum { TOKEN_END = 0, TOKEN_WORD = 'w', TOKEN_QUOTED = '"', TOKEN_DIRECTIVE = '#' };

typedef struct {
    int kind;
    size_t start, end;
} Token;

/* The first token at or after i. A preprocessor directive is one token, with
 * its continuation lines. */
Token source_token_at(const SourceText *s, size_t i);

bool source_is_word_char(char c);

/* Length of a backslash and the line end after it, or 0. */
size_t source_line_splice(const SourceText *s, size_t i);

/* End of the comment starting at i, or i if there is none. */
size_t source_skip_comment(const SourceText *s, size_t i);

/* End of the string or character starting at i. */
size_t source_skip_quoted(const SourceText *s, size_t i);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_SOURCE_TOKENS_H */
