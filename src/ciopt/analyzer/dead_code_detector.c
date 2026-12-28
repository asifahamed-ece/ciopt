#include "dead_code_detector.h"
#include "control_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DeadCodeAnalysis *dead_code_analysis_create(void)
{
    return (DeadCodeAnalysis *)calloc(1, sizeof(DeadCodeAnalysis));
}

static void _free_item(DeadCodeItem *item)
{
    free(item->kind);
    free(item->name);
    free(item->description);
    free(item->suggestion);
}

void dead_code_analysis_free(DeadCodeAnalysis *dca)
{
    if (!dca) return;
    for (size_t i = 0; i < dca->count; i++) _free_item(&dca->items[i]);
    free(dca->items);
    free(dca);
}

static void _count_kind(DeadCodeAnalysis *dca, const char *kind, int change)
{
    if (strcmp(kind, "unreachable") == 0) dca->unreachable_count += change;
    else if (strcmp(kind, "unused_variable") == 0) dca->unused_variable_count += change;
}

int dead_code_analysis_add(DeadCodeAnalysis *dca, const char *kind,
                            int lineno, int end_lineno, const char *name,
                            const char *desc, const char *suggestion)
{
    if (!dca) return -1;
    if (dca->count >= dca->capacity) {
        size_t new_cap = dca->capacity ? dca->capacity * 2 : 8;
        DeadCodeItem *new_i = (DeadCodeItem *)realloc(dca->items,
            new_cap * sizeof(DeadCodeItem));
        if (!new_i) return -1;
        dca->items = new_i;
        dca->capacity = new_cap;
    }
    DeadCodeItem *item = &dca->items[dca->count++];
    item->kind = strdup(kind);
    item->lineno = lineno;
    item->end_lineno = end_lineno;
    item->name = name ? strdup(name) : NULL;
    item->description = strdup(desc);
    item->suggestion = strdup(suggestion);

    _count_kind(dca, kind, 1);
    return 0;
}

void dead_code_analysis_remove_if(DeadCodeAnalysis *dca,
                                  bool (*silenced)(const DeadCodeItem *item, void *ctx),
                                  void *ctx)
{
    if (!dca) return;
    size_t kept = 0;
    for (size_t i = 0; i < dca->count; i++) {
        DeadCodeItem *item = &dca->items[i];
        if (!silenced(item, ctx)) {
            dca->items[kept++] = *item;
            continue;
        }
        if (item->kind) _count_kind(dca, item->kind, -1);
        _free_item(item);
    }
    dca->count = kept;
}

/* A stray `;`, the `break;` people write after `return` in a switch, or a last
 * `return` after exit() that is only there to satisfy the compiler */
static bool _is_harmless(const CioptNode *stmt, bool last)
{
    return stmt->type == CIOPT_NODE_BREAK || (last && stmt->type == CIOPT_NODE_RETURN) ||
           (stmt->type == CIOPT_NODE_EXPR_STMT && !stmt->data.expr_stmt.expr);
}

static void _check_unreachable(CioptNode *node, void *ctx)
{
    DeadCodeAnalysis *dca = (DeadCodeAnalysis *)ctx;
    if (node->type != CIOPT_NODE_BLOCK) {
        ciopt_node_visit_children(node, _check_unreachable, dca);
        return;
    }

    bool reachable = true;
    for (size_t i = 0; i < node->data.block.stmts.count; i++) {
        CioptNode *stmt = node->data.block.stmts.nodes[i];
        /* A label or case can be reached from elsewhere */
        if (!reachable && ciopt_has_entry_point(stmt)) reachable = true;
        if (!reachable) {
            if (!_is_harmless(stmt, i + 1 == node->data.block.stmts.count))
                dead_code_analysis_add(dca, "unreachable",
                    stmt->lineno, stmt->end_lineno, "",
                    "Unreachable code: the statements before it never continue here",
                    "Remove unreachable code or restructure control flow.");
            continue;
        }
        _check_unreachable(stmt, dca);
        if (ciopt_never_continues(stmt)) reachable = false;
    }
}

DeadCodeAnalysis *detect_dead_code(CioptNode *func_node)
{
    if (!func_node || func_node->type != CIOPT_NODE_FUNCTION_DEF) return NULL;

    DeadCodeAnalysis *dca = dead_code_analysis_create();
    /* What could not be parsed may be the #else that makes the rest reachable */
    if (dca && func_node->data.func_def.body && !func_node->data.func_def.has_syntax_error)
        _check_unreachable(func_node->data.func_def.body, dca);
    return dca;
}
