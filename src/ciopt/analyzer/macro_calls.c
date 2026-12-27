#include "embedded_index.h"
#include "../parser/ts_parser.h"
#include "../utils/string_builder.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MACRO_DEPTH 8
#define MAX_MACRO_WORDS 300

/* The definition of the same name before this one, or NULL. */
static const CioptMacro *_earlier(const FileIndex *index, const CioptMacro *macro)
{
    return macro > index->program->data.program.macros && strcmp(macro[-1].name, macro->name) == 0
        ? macro - 1 : NULL;
}

static bool _has_word_within(const FileIndex *index, const char *macro, WordTest test,
                             int depth, int *words_left)
{
    /* Every definition of the name counts, whatever #if it is in */
    for (const CioptMacro *found = ciopt_find_macro(index->program, macro); found;
         found = _earlier(index, found)) {
        if (--*words_left < 0) return true;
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
    }
    return false;
}

/* Bodies too large to read are taken to contain anything. */
bool macro_has_word(const FileIndex *index, const char *macro, WordTest test)
{
    int words_left = MAX_MACRO_WORDS;
    return macro && _has_word_within(index, macro, test, 0, &words_left);
}

/* The body as the only statement of a function. NULL if out of memory. */
static CioptNode *_parse_body(const char *body)
{
    StringBuilder *source = sb_create();
    bool ok = sb_appendf(source, "void f(void) { %s\n;}", body) == 0;
    char *text = NULL;
    sb_free(source, &text);
    CioptNode *program = NULL;
    TsParseInfo info = { 0 };
    if (ok) {
        /* printf(format, ##__VA_ARGS__) */
        for (char *paste = text; (paste = strstr(paste, "##")) != NULL;) paste[0] = paste[1] = ' ';
        program = ts_parse_c_buffer(text, strlen(text), &info);
    }
    free(text);
    if (!info.out_of_memory) return program;
    ciopt_node_free(program);
    return NULL;
}

/* With different definitions, as in #if and #else, nobody says which one holds. */
static bool _has_one_meaning(const FileIndex *index, const CioptMacro *macro)
{
    const char *params = macro->params ? macro->params : "";
    for (const CioptMacro *other = macro; (other = _earlier(index, other)) != NULL;)
        if (strcmp(other->body, macro->body) != 0 || !other->params != !macro->params ||
            (other->params && strcmp(other->params, params) != 0)) return false;
    return true;
}

static bool _is_param(const CioptMacro *macro, const char *name)
{
    size_t length = strlen(name);
    for (const char *p = macro->params; p && *p;) {
        size_t n = strcspn(p, ", \t.");
        if (n == length && strncmp(p, name, n) == 0) return true;
        p += n ? n : 1;
    }
    return false;
}

/* The call or the other name that a macro stands for, or NULL. */
static const CioptNode *_expand_macro(FileIndex *index, const CioptMacro *macro)
{
    CioptNode *tree = (CioptNode *)hashmap_get(index->expansions, macro->name);
    if (!tree) {
        tree = _parse_body(_has_one_meaning(index, macro) ? macro->body : "");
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
    const char *name = !body ? NULL : body->type == CIOPT_NODE_IDENTIFIER ? body->data.identifier.name :
                       body->type == CIOPT_NODE_CALL && !body->data.call.callee ? body->data.call.name : NULL;
    return name && !_is_param(macro, name) ? body : NULL;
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
        const CioptNode *body = _expand_macro(index, macro);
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

/* A timeout, or what the macro given as a timeout stands for. */
static const CioptNode *_timeout(FileIndex *index, const EmbeddedFunction *function, const CioptNode *node)
{
    const CioptNode *plain = without_casts(node);
    if (!plain || plain->type != CIOPT_NODE_IDENTIFIER || is_local(function, plain->data.identifier.name))
        return node;
    const CioptMacro *macro = ciopt_find_macro(index->program, plain->data.identifier.name);
    const CioptNode *body = macro ? _expand_macro(index, macro) : NULL;
    return body ? body : node;
}

bool waits(FileIndex *index, const EmbeddedFunction *function, const CallSite *site, size_t argument)
{
    const CioptNodeList *args = &site->call->data.call.args;
    if (argument >= args->count) return false;
    const CioptNode *timeout = args->nodes[argument];
    /* In a macro the name may be a parameter */
    if (site->call == site->node) timeout = _timeout(index, function, timeout);
    Value value = evaluate(function, timeout);
    return value.kind == VALUE_KNOWN && value.number != 0;
}
