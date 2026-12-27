#include "macro_table.h"
#include "source_tokens.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* A copy of a directive as one line, with a space for each comment. */
static char *_flatten(const SourceText *s, Token directive)
{
    char *line = (char *)malloc(directive.end - directive.start + 1);
    if (!line) return NULL;
    size_t n = 0;
    for (size_t i = directive.start, quoted_end = 0; i < directive.end;) {
        size_t next = source_line_splice(s, i);
        if (next) {
            i += next;
            continue;
        }
        if (i >= quoted_end) {
            if ((next = source_skip_comment(s, i)) != i) {
                line[n++] = ' ';
                i = next;
                continue;
            }
            if (s->source[i] == '"' || s->source[i] == '\'') quoted_end = source_skip_quoted(s, i);
        }
        line[n++] = s->source[i++];
    }
    while (n > 0 && isspace((unsigned char)line[n - 1])) n--;
    line[n] = '\0';
    return line;
}

static char *_skip_space(char *text)
{
    while (isspace((unsigned char)*text)) text++;
    return text;
}

static char *_skip_name(char *text)
{
    while (source_is_word_char(*text)) text++;
    return text;
}

/* True for `name` and `name(...)`. */
static bool _is_name_or_call(const char *body)
{
    SourceText text = { body, strlen(body) };
    Token token = source_token_at(&text, 0);
    if (token.kind != TOKEN_WORD || isdigit((unsigned char)body[0])) return false;
    token = source_token_at(&text, token.end);
    if (token.kind == TOKEN_END) return true;
    if (token.kind != '(') return false;
    for (int depth = 1; depth > 0;) {
        token = source_token_at(&text, token.end);
        if (token.kind == TOKEN_END) return false;
        if (token.kind == '(') depth++;
        if (token.kind == ')') depth--;
    }
    return source_token_at(&text, token.end).kind == TOKEN_END;
}

/* Split `#define name(parameters) body`. False if it is something else. */
static bool _parse_define(char *line, CioptMacro *macro)
{
    char *word = _skip_space(line + 1);
    char *end = _skip_name(word);
    if (end - word != 6 || memcmp(word, "define", 6) != 0) return false;
    char *name = _skip_space(end);
    end = _skip_name(name);
    if (end == name) return false;
    bool has_params = *end == '(';
    char *body = has_params ? strchr(end, ')') : end;
    if (!body) return false;
    body = _skip_space(has_params ? body + 1 : body);
    if (!has_params && !_is_name_or_call(body)) return false;
    *end = '\0';
    macro->name = strdup(name);
    macro->body = strdup(body);
    return macro->name && macro->body;
}

static int _compare_macros(const void *a, const void *b)
{
    const CioptMacro *x = (const CioptMacro *)a, *y = (const CioptMacro *)b;
    int order = strcmp(x->name, y->name);
    return order ? order : (x->lineno > y->lineno) - (x->lineno < y->lineno);
}

static bool _add_macro(CioptNode *program, CioptMacro macro, size_t *capacity)
{
    size_t count = program->data.program.macros_count;
    if (count == *capacity) {
        size_t larger = *capacity ? *capacity * 2 : 32;
        CioptMacro *grown = (CioptMacro *)realloc(program->data.program.macros,
                                                  larger * sizeof(CioptMacro));
        if (!grown) return false;
        program->data.program.macros = grown;
        *capacity = larger;
    }
    program->data.program.macros[count] = macro;
    program->data.program.macros_count++;
    return true;
}

void collect_macros(const char *source, size_t length, CioptNode *program)
{
    SourceText text = { source, length };
    size_t capacity = 0, counted = 0;
    int lineno = 1;
    for (Token token = source_token_at(&text, 0); token.kind != TOKEN_END;
         token = source_token_at(&text, token.end)) {
        if (token.kind != TOKEN_DIRECTIVE) continue;
        for (; counted < token.start; counted++) lineno += source[counted] == '\n';
        CioptMacro macro = { NULL, NULL, lineno };
        char *line = _flatten(&text, token);
        if (!line || !_parse_define(line, &macro) || !_add_macro(program, macro, &capacity)) {
            free(macro.name);
            free(macro.body);
        }
        free(line);
    }
    if (program->data.program.macros_count > 1)
        qsort(program->data.program.macros, program->data.program.macros_count,
              sizeof(CioptMacro), _compare_macros);
}
