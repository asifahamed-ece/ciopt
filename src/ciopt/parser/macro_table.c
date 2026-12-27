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

/* Split `#define name(params) body`; the name stays NULL for another directive.
 * False if out of memory. */
static bool _parse_define(char *line, CioptMacro *macro)
{
    char *word = _skip_space(line + 1);
    char *end = _skip_name(word);
    if (end - word != 6 || memcmp(word, "define", 6) != 0) return true;
    char *name = _skip_space(end);
    char *body = end = _skip_name(name);
    if (end == name) return true;
    char *params = *end == '(' ? end + 1 : NULL;
    if (params) {
        body = strchr(params, ')');
        if (!body) return true;
        *body++ = '\0';
    }
    body = _skip_space(body);
    macro->body = strdup(body);
    if (params) macro->params = strdup(params);
    *end = '\0';
    macro->name = strdup(name);
    return macro->name && macro->body && (macro->params || !params);
}

/* How many #if groups are open, counted from an #if 0. In compiled code it is 0. */
static int _off_depth(char *line, int depth)
{
    char *word = _skip_space(line + 1);
    if (strncmp(word, "if", 2) == 0) {
        char *end = _skip_name(word);
        if (depth > 0) return depth + 1;
        return end - word == 2 && strcmp(_skip_space(end), "0") == 0;
    }
    if (depth > 0 && strncmp(word, "endif", 5) == 0) return depth - 1;
    return depth == 1 && strncmp(word, "el", 2) == 0 ? 0 : depth;
}

static void _free_macro(CioptMacro *macro)
{
    free(macro->name);
    free(macro->params);
    free(macro->body);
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

bool collect_macros(const char *source, size_t length, CioptNode *program)
{
    SourceText text = { source, length };
    size_t capacity = 0, counted = 0;
    int lineno = 1, off = 0;
    bool ok = true;
    for (Token token = source_token_at(&text, 0); ok && token.kind != TOKEN_END;
         token = source_token_at(&text, token.end)) {
        if (token.kind != TOKEN_DIRECTIVE) continue;
        for (; counted < token.start; counted++) lineno += source[counted] == '\n';
        CioptMacro macro = { .lineno = lineno };
        char *line = _flatten(&text, token);
        if (line) off = _off_depth(line, off);
        ok = line && (off > 0 || _parse_define(line, &macro));
        if (ok && macro.name) ok = _add_macro(program, macro, &capacity);
        if (!ok || !macro.name) _free_macro(&macro);
        free(line);
    }
    if (program->data.program.macros_count > 1)
        qsort(program->data.program.macros, program->data.program.macros_count,
              sizeof(CioptMacro), _compare_macros);
    return ok;
}
