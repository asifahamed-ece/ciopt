#include "control_flow.h"
#include <string.h>

typedef struct {
    CioptPredicate pred;
    void *ctx;
    bool found;
} Search;

static void _search(CioptNode *node, void *ctx)
{
    Search *search = (Search *)ctx;
    if (search->found) return;
    if (search->pred(node, search->ctx)) search->found = true;
    else ciopt_node_visit_children(node, _search, search);
}

bool ciopt_any_node(CioptNode *root, CioptPredicate pred, void *ctx)
{
    Search search = { pred, ctx, false };
    if (root) _search(root, &search);
    return search.found;
}

CioptNode *ciopt_loop_condition(const CioptNode *loop)
{
    return loop->type == CIOPT_NODE_FOR ? loop->data.for_loop.condition
                                        : loop->data.loop.condition;
}

CioptNode *ciopt_loop_body(const CioptNode *loop)
{
    return loop->type == CIOPT_NODE_FOR ? loop->data.for_loop.body
                                        : loop->data.loop.body;
}

/* Does anything in here leave the loop it belongs to? A break inside a nested
 * loop or switch only leaves that one. */
typedef struct {
    bool break_counts;
    bool found;
} ExitSearch;

static void _find_exit(CioptNode *node, void *ctx)
{
    ExitSearch *search = (ExitSearch *)ctx;
    if (search->found) return;
    if (node->type == CIOPT_NODE_RETURN || node->type == CIOPT_NODE_GOTO ||
        (node->type == CIOPT_NODE_BREAK && search->break_counts)) {
        search->found = true;
        return;
    }
    ExitSearch inner = *search;
    if (ciopt_node_is_loop(node->type) || node->type == CIOPT_NODE_SWITCH)
        inner.break_counts = false;
    ciopt_node_visit_children(node, _find_exit, &inner);
    search->found = inner.found;
}

bool ciopt_loop_is_endless(const CioptNode *loop)
{
    const CioptNode *condition = ciopt_loop_condition(loop);
    if (condition ? !(condition->type == CIOPT_NODE_INT_LITERAL &&
                      condition->data.int_literal.value != 0)
                  : loop->type != CIOPT_NODE_FOR)
        return false;
    ExitSearch search = { true, false };
    if (ciopt_loop_body(loop)) _find_exit(ciopt_loop_body(loop), &search);
    return !search.found;
}

static bool _is_noreturn_call(const CioptNode *node)
{
    static const char *names[] = { "exit", "_exit", "_Exit", "abort", "quick_exit", "longjmp" };
    if (!node || node->type != CIOPT_NODE_CALL || !node->data.call.name) return false;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (strcmp(node->data.call.name, names[i]) == 0) return true;
    return false;
}

static bool _is_entry_point(CioptNode *node, void *ctx)
{
    (void)ctx;
    return node->type == CIOPT_NODE_LABEL || node->type == CIOPT_NODE_CASE;
}

bool ciopt_has_entry_point(CioptNode *stmt)
{
    return ciopt_any_node(stmt, _is_entry_point, NULL);
}

static bool _ends(CioptNode *stmt, bool continue_counts)
{
    if (!stmt) return false;
    switch (stmt->type) {
        case CIOPT_NODE_RETURN:
        case CIOPT_NODE_BREAK:
        case CIOPT_NODE_GOTO:
            return true;
        case CIOPT_NODE_CONTINUE:
            return continue_counts;
        case CIOPT_NODE_EXPR_STMT:
            return _is_noreturn_call(stmt->data.expr_stmt.expr);
        case CIOPT_NODE_LABEL:
            return _ends(stmt->data.label.body, continue_counts);
        case CIOPT_NODE_IF:
            return _ends(stmt->data.if_stmt.then_body, continue_counts) &&
                   _ends(stmt->data.if_stmt.else_body, continue_counts);
        case CIOPT_NODE_FOR:
        case CIOPT_NODE_WHILE:
        case CIOPT_NODE_DO_WHILE:
            return ciopt_loop_is_endless(stmt);
        case CIOPT_NODE_BLOCK: {
            bool ended = false;
            for (size_t i = 0; i < stmt->data.block.stmts.count; i++) {
                CioptNode *child = stmt->data.block.stmts.nodes[i];
                if (ended && ciopt_has_entry_point(child)) ended = false;
                if (!ended) ended = _ends(child, continue_counts);
            }
            return ended;
        }
        default:
            return false;
    }
}

bool ciopt_never_continues(CioptNode *stmt)
{
    return _ends(stmt, true);
}

static bool _is_continue(CioptNode *node, void *ctx)
{
    (void)ctx;
    return node->type == CIOPT_NODE_CONTINUE;
}

bool ciopt_always_leaves_loop(CioptNode *body)
{
    return _ends(body, false) && !ciopt_any_node(body, _is_continue, NULL);
}
