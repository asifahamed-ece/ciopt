#include "embedded_index.h"
#include "control_flow.h"
#include "handler_reach.h"
#include "../parser/source_tokens.h"
#include "../utils/string_builder.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* A variable at file scope */
typedef struct {
    const char *name;
    bool is_suspect;            /* a compiler may keep its value in a register */
    int writer;                 /* a function that writes it in an interrupt, or -1 */
} Variable;

typedef struct {
    FileIndex *index;
    const Reach *reach;
    HashMap *by_name;           /* name -> position in variables, plus 1 */
    Variable *variables;
    size_t count;
    size_t capacity;
    size_t function;            /* the function that is looked at */
} Scan;

static bool _is_op(const char *op, const char *wanted)
{
    return op && strcmp(op, wanted) == 0;
}

/* The function that is looked at sees the variable, not a local of that name. */
static Variable *_variable(const Scan *s, const char *name)
{
    size_t found = name ? (size_t)(uintptr_t)hashmap_get(s->by_name, name) : 0;
    if (found == 0 || is_local(&s->index->functions[s->function], name)) return NULL;
    return &s->variables[found - 1];
}

/* =========================================================================
 * Variables without volatile whose address is not taken in this file
 * ========================================================================= */

static void _add_variable(Scan *s, const CioptNode *node)
{
    const char *name = node->data.var_decl.name;
    size_t found = (size_t)(uintptr_t)hashmap_get(s->by_name, name);
    /* Not only static ones: without a call in the loop, the compiler need not
     * think of what other files do to the variable. */
    bool is_suspect = node->data.var_decl.is_plain_number && !node->data.var_decl.is_volatile;
    if (found > 0) {            /* the other half of an #if may say volatile */
        if (!is_suspect) s->variables[found - 1].is_suspect = false;
        return;
    }
    if (s->count == s->capacity) {
        size_t capacity = s->capacity ? s->capacity * 2 : 32;
        Variable *grown = (Variable *)realloc(s->variables, capacity * sizeof(Variable));
        if (!grown) { s->index->failed = true; return; }
        s->variables = grown;
        s->capacity = capacity;
    }
    s->variables[s->count++] = (Variable){ name, is_suspect, -1 };
    if (hashmap_put(s->by_name, name, (void *)(uintptr_t)s->count) != 0) s->index->failed = true;
}

static void _collect_variables(CioptNode *node, void *ctx)
{
    if (node->type == CIOPT_NODE_COMMA) ciopt_node_visit_children(node, _collect_variables, ctx);
    else if (node->type == CIOPT_NODE_VARIABLE_DECL && node->data.var_decl.name)
        _add_variable((Scan *)ctx, node);
}

/* What a macro does with a variable is not followed. */
static void _exclude_macro_words(Scan *s)
{
    const CioptNode *program = s->index->program;
    for (size_t i = 0; i < program->data.program.macros_count; i++) {
        const CioptMacro *macro = &program->data.program.macros[i];
        size_t named = (size_t)(uintptr_t)hashmap_get(s->by_name, macro->name);
        if (named > 0) s->variables[named - 1].is_suspect = false;
        SourceText text = { macro->body, strlen(macro->body) };
        for (Token t = source_token_at(&text, 0); t.kind != TOKEN_END; t = source_token_at(&text, t.end)) {
            char word[128];
            size_t length = t.end - t.start;
            if (t.kind != TOKEN_WORD || length >= sizeof(word)) continue;
            memcpy(word, macro->body + t.start, length);
            word[length] = '\0';
            size_t found = (size_t)(uintptr_t)hashmap_get(s->by_name, word);
            if (found > 0) s->variables[found - 1].is_suspect = false;
        }
    }
}

/* The variable that x = 1, x++ and x-- change, or NULL. */
static const char *_written_name(const CioptNode *node)
{
    const CioptNode *target = NULL;
    if (node->type == CIOPT_NODE_ASSIGNMENT)
        target = node->data.assignment.target;
    else if (node->type == CIOPT_NODE_UNARY_OP &&
             (_is_op(node->data.unary_op.op, "++") || _is_op(node->data.unary_op.op, "--")))
        target = node->data.unary_op.operand;
    target = without_casts(target);
    return target && target->type == CIOPT_NODE_IDENTIFIER ? target->data.identifier.name : NULL;
}

static void _note_use(CioptNode *node, void *ctx)
{
    Scan *s = (Scan *)ctx;
    if (node->type == CIOPT_NODE_UNARY_OP && _is_op(node->data.unary_op.op, "&")) {
        const CioptNode *object = without_casts(node->data.unary_op.operand);
        Variable *taken = object && object->type == CIOPT_NODE_IDENTIFIER
            ? _variable(s, object->data.identifier.name) : NULL;
        if (taken) taken->is_suspect = false;
    }
    Variable *written = _variable(s, _written_name(node));
    const Reach *reach = &s->reach[s->function];
    if (written && written->writer < 0 && reach->is_certain && reach->is_exclusive &&
        !s->index->functions[s->function].has_twin) written->writer = (int)s->function;
    ciopt_node_visit_children(node, _note_use, s);
}

/* At file scope: static bool *p = &flag; */
static void _note_address(CioptNode *node, void *ctx)
{
    Scan *s = (Scan *)ctx;
    if (node->type == CIOPT_NODE_IDENTIFIER) {
        size_t found = (size_t)(uintptr_t)hashmap_get(s->by_name, node->data.identifier.name);
        if (found > 0) s->variables[found - 1].is_suspect = false;
    }
    if (node->type != CIOPT_NODE_FUNCTION_DEF) ciopt_node_visit_children(node, _note_address, s);
}

/* =========================================================================
 * Loops that wait for such a variable
 * ========================================================================= */

typedef struct {
    const Scan *scan;
    const CioptNode *loop;
} LoopSearch;

static bool _is_empty(const CioptNode *node)
{
    if (!node) return true;
    if (node->type == CIOPT_NODE_EXPR_STMT) return !node->data.expr_stmt.expr;
    if (node->type == CIOPT_NODE_CONTINUE) return true;
    if (node->type != CIOPT_NODE_BLOCK) return false;
    for (size_t i = 0; i < node->data.block.stmts.count; i++)
        if (!_is_empty(node->data.block.stmts.nodes[i])) return false;
    return true;
}

static bool _is_call_word(const char *word, bool is_call)
{
    static const char *const words[] = { "asm", "__asm", "__asm__", "__ASM" };
    return is_call || name_in(word, words, COUNT_OF(words));
}

/* Anything that may make the compiler read the variable again */
static bool _may_reread(CioptNode *node, void *ctx)
{
    const LoopSearch *search = (const LoopSearch *)ctx;
    const FileIndex *index = search->scan->index;
    if (node->type == CIOPT_NODE_CALL || node->type == CIOPT_NODE_ASM) return true;
    if (node->type == CIOPT_NODE_EXPR_STMT) {
        /* NOP; is a macro. The parser takes one for __WFI() for a constant. */
        const CioptNode *expr = without_casts(node->data.expr_stmt.expr);
        return expr && (expr->type == CIOPT_NODE_IDENTIFIER || expr->type == CIOPT_NODE_INT_LITERAL);
    }
    return node->type == CIOPT_NODE_IDENTIFIER &&
           macro_has_word(index, node->data.identifier.name, _is_call_word);
}

/* Everything but the start of a for loop */
static bool _any_in_loop(const CioptNode *loop, CioptPredicate pred, void *ctx)
{
    return ciopt_any_node(ciopt_loop_condition(loop), pred, ctx) ||
           ciopt_any_node(ciopt_loop_body(loop), pred, ctx) ||
           (loop->type == CIOPT_NODE_FOR && ciopt_any_node(loop->data.for_loop.update, pred, ctx));
}

static bool _writes_name(CioptNode *node, void *ctx)
{
    const char *written = _written_name(node);
    return written && strcmp(written, (const char *)ctx) == 0;
}

static bool _is_written_in(const CioptNode *loop, const char *name)
{
    return _any_in_loop(loop, _writes_name, (void *)name);
}

static bool _uses_changed(CioptNode *node, void *ctx)
{
    return node->type == CIOPT_NODE_IDENTIFIER &&
           _is_written_in(((const LoopSearch *)ctx)->loop, node->data.identifier.name);
}

/* A suspect that is compared itself, not one that selects what is compared. */
static Variable *_compared_flag(const Scan *s, const CioptNode *node)
{
    node = without_casts(node);
    if (!node) return NULL;
    if (node->type == CIOPT_NODE_IDENTIFIER) {
        Variable *variable = _variable(s, node->data.identifier.name);
        return variable && variable->is_suspect && variable->writer >= 0 ? variable : NULL;
    }
    if (node->type == CIOPT_NODE_UNARY_OP && !_is_op(node->data.unary_op.op, "*"))
        return _compared_flag(s, node->data.unary_op.operand);
    if (node->type != CIOPT_NODE_BINARY_OP) return NULL;
    Variable *left = _compared_flag(s, node->data.binary_op.left);
    return left ? left : _compared_flag(s, node->data.binary_op.right);
}

/* A part of the condition that only an interrupt can change. */
static Variable *_awaited(LoopSearch *search, CioptNode *condition)
{
    if (!condition) return NULL;
    if (condition->type == CIOPT_NODE_BINARY_OP &&
        (_is_op(condition->data.binary_op.op, "&&") || _is_op(condition->data.binary_op.op, "||"))) {
        Variable *left = _awaited(search, condition->data.binary_op.left);
        return left ? left : _awaited(search, condition->data.binary_op.right);
    }
    Variable *flag = _compared_flag(search->scan, condition);
    return flag && !ciopt_any_node(condition, _uses_changed, search) ? flag : NULL;
}

/* for (i = 0; ready && i < n; i++) work(); ends without the interrupt, and may
 * well mean to read the variable once. With an empty body it can only wait. */
static bool _only_waits(LoopSearch *search)
{
    return _is_empty(ciopt_loop_body(search->loop)) ||
           !ciopt_any_node(ciopt_loop_condition(search->loop), _uses_changed, search);
}

static void _report(Scan *s, const CioptNode *loop, const Variable *flag)
{
    const EmbeddedFunction *functions = s->index->functions;
    const char *writer = functions[flag->writer].name;
    const char *handler = functions[s->reach[flag->writer].handler].name;
    StringBuilder *text = sb_create();
    if (!text) { s->index->failed = true; return; }
    sb_appendf(text, "This loop may never see '%s' change: %s() writes it in an interrupt",
               flag->name, writer);
    if (strcmp(writer, handler) != 0) sb_appendf(text, " (from %s())", handler);
    if (sb_append(text, ", but without volatile the compiler may read it only once") != 0)
        s->index->failed = true;
    report_finding(s->index, s->function, "missing_volatile", PATTERN_WARNING,
                   loop->lineno, loop->end_lineno, sb_to_string(text),
                   "Declare the variable volatile. That does not make longer updates such as "
                   "x++ atomic; protect those separately.", NULL);
    sb_free(text, NULL);
}

static void _check_loops(CioptNode *node, void *ctx)
{
    Scan *s = (Scan *)ctx;
    ciopt_node_visit_children(node, _check_loops, s);
    if (!ciopt_node_is_loop(node->type)) return;
    LoopSearch search = { .scan = s, .loop = node };
    const Variable *flag = _awaited(&search, ciopt_loop_condition(node));
    if (flag && _only_waits(&search) && !_any_in_loop(node, _may_reread, &search) &&
        !ciopt_always_leaves_loop(ciopt_loop_body(node))) _report(s, node, flag);
}

static void _scan_functions(Scan *s, CioptVisitor visit)
{
    for (s->function = 0; s->function < s->index->count && !s->index->failed; s->function++) {
        CioptNode *body = s->index->functions[s->function].node->data.func_def.body;
        if (body) visit(body, s);
    }
}

static void _check_reader(CioptNode *body, void *ctx)
{
    const Scan *s = (const Scan *)ctx;
    const EmbeddedFunction *function = &s->index->functions[s->function];
    if (s->reach[s->function].handler < 0 && !function->has_twin &&
        !function->node->data.func_def.has_syntax_error) _check_loops(body, ctx);
}

void check_missing_volatile(FileIndex *index)
{
    Reach *reach = find_reach(index);
    Scan s = { .index = index, .reach = reach, .by_name = hashmap_create(0) };
    bool any = false;
    for (size_t i = 0; reach && i < index->count; i++) any = any || reach[i].handler >= 0;
    if (!reach || !s.by_name) index->failed = true;
    if (any && !index->failed) {
        const CioptNodeList *stmts = &index->program->data.block.stmts;
        for (size_t i = 0; i < stmts->count; i++) _collect_variables(stmts->nodes[i], &s);
        for (size_t i = 0; i < stmts->count; i++) _note_address(stmts->nodes[i], &s);
        _exclude_macro_words(&s);
        _scan_functions(&s, _note_use);
        _scan_functions(&s, _check_reader);
    }
    hashmap_free(s.by_name, NULL);
    free(s.variables);
    free(reach);
}
