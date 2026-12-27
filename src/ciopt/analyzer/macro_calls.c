#include "embedded_index.h"
#include "../parser/ts_parser.h"
#include "../utils/string_builder.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MACRO_DEPTH 8
#define MAX_MACRO_WORDS 300

static bool _has_word_within(const FileIndex *index, const char *macro, WordTest test,
                             int depth, int *words_left)
{
    const CioptMacro *found = ciopt_find_macro(index->program, macro);
    const CioptMacro *first = index->program->data.program.macros;
    /* Every definition of the name counts, whatever #if it is in */
    for (; found && found >= first && strcmp(found->name, macro) == 0; found--) {
        for (const char *p = found->body; *p;) {
            char word[64];
            size_t n = 0;
            while (isalnum((unsigned char)p[n]) || p[n] == '_') n++;
            if (n == 0) { p++; continue; }
            if (--*words_left < 0) return true;
            size_t kept = n < sizeof(word) ? n : sizeof(word) - 1;
            memcpy(word, p, kept);
            word[kept] = '\0';
            for (p += n; isspace((unsigned char)*p);) p++;
            if (test(word, *p == '(') ||
                (depth < MAX_MACRO_DEPTH &&
                 _has_word_within(index, word, test, depth + 1, words_left))) return true;
        }
        if (found == first) break;
    }
    return false;
}

/* Bodies too large to read are taken to contain anything. */
bool macro_has_word(const FileIndex *index, const char *macro, WordTest test)
{
    int words_left = MAX_MACRO_WORDS;
    return macro && _has_word_within(index, macro, test, 0, &words_left);
}

static CioptNode *_parse_body(const char *body)
{
    StringBuilder *source = sb_create();
    if (!source) return NULL;
    sb_appendf(source, "void f(void) { %s\n;}", body);
    char *text = NULL;
    sb_free(source, &text);
    if (!text) return NULL;
    /* printf(format, ##__VA_ARGS__) */
    for (char *paste = text; (paste = strstr(paste, "##")) != NULL;) paste[0] = paste[1] = ' ';
    CioptNode *program = ts_parse_c_buffer(text, strlen(text), NULL);
    free(text);
    return program;
}

/* The call or the other name that a macro stands for, or NULL. */
static const CioptNode *_expand(FileIndex *index, const CioptMacro *macro)
{
    CioptNode *tree = (CioptNode *)hashmap_get(index->expansions, macro->name);
    if (!tree) {
        tree = _parse_body(macro->body);
        if (!tree || hashmap_put(index->expansions, macro->name, tree) != 0) {
            ciopt_node_free(tree);
            index->failed = true;
            return NULL;
        }
    }
    const CioptNode *function = tree->data.block.stmts.count == 1 ? tree->data.block.stmts.nodes[0] : NULL;
    if (!function || function->type != CIOPT_NODE_FUNCTION_DEF ||
        function->data.func_def.has_syntax_error || !function->data.func_def.body) return NULL;
    const CioptNode *body = NULL;
    const CioptNodeList *stmts = &function->data.func_def.body->data.block.stmts;
    for (size_t i = 0; i < stmts->count; i++) {
        if (stmts->nodes[i]->type != CIOPT_NODE_EXPR_STMT) return NULL;
        const CioptNode *expr = without_casts(stmts->nodes[i]->data.expr_stmt.expr);
        if (body && expr) return NULL;
        if (expr) body = expr;      /* a semicolon in the body leaves an empty statement */
    }
    return body && (body->type == CIOPT_NODE_IDENTIFIER ||
                    (body->type == CIOPT_NODE_CALL && !body->data.call.callee)) ? body : NULL;
}

/* A function of this file comes first, then a macro, then the outside world. */
CallSite resolve_call(FileIndex *index, const EmbeddedFunction *function, const CioptNode *node)
{
    CallSite site = { node, NULL, -1, NULL, node, false };
    bool is_call = node->type == CIOPT_NODE_CALL;
    const char *name = !is_call ? node->data.identifier.name
                     : node->data.call.callee ? NULL : node->data.call.name;
    if (!name || is_local(function, name) || hashmap_contains(index->globals, name)) return site;
    if (is_call) site.name = name;
    for (int depth = 0; depth < MAX_MACRO_DEPTH; depth++) {
        int target = find_function(index, name);
        const CioptMacro *macro = target < 0 ? ciopt_find_macro(index->program, name) : NULL;
        if (!macro) {
            site.target = is_call ? target : -1;
            site.api = is_call && target < 0 ? name : NULL;
            return site;
        }
        site.is_macro = true;
        const CioptNode *body = _expand(index, macro);
        if (!body) return site;
        if (body->type == CIOPT_NODE_CALL) {
            is_call = true;
            site.call = body;
            site.name = site.name ? site.name : node->data.identifier.name;
        }
        name = body->type == CIOPT_NODE_CALL ? body->data.call.name : body->data.identifier.name;
    }
    return site;
}
