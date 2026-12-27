#include "embedded_index.h"
#include "control_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALWAYS ((size_t)-1)

/* Calls that can wait, and which argument says how long. */
static const struct { const char *name; size_t timeout; } _blocking[] = {
    { "vTaskDelay", 0 }, { "osDelay", 0 },
    { "vTaskDelayUntil", ALWAYS }, { "xTaskDelayUntil", ALWAYS }, { "osDelayUntil", ALWAYS },
    { "ulTaskNotifyTake", 1 }, { "ulTaskNotifyTakeIndexed", 2 },
    { "xTaskNotifyWait", 3 }, { "xTaskNotifyWaitIndexed", 4 },
    { "xEventGroupWaitBits", 4 }, { "xEventGroupSync", 3 },
    { "xQueueSend", 2 }, { "xQueueSendToBack", 2 }, { "xQueueSendToFront", 2 },
    { "xQueueReceive", 2 }, { "xQueuePeek", 2 }, { "xQueueSelectFromSet", 1 },
    { "xSemaphoreTake", 1 }, { "xSemaphoreTakeRecursive", 1 }, { "xTimerStart", 1 },
    { "xStreamBufferSend", 3 }, { "xStreamBufferReceive", 3 },
    { "xMessageBufferSend", 3 }, { "xMessageBufferReceive", 3 },
    { "osSemaphoreAcquire", 1 }, { "osMutexAcquire", 1 },
    { "osMessageQueuePut", 3 }, { "osMessageQueueGet", 3 },
    { "osEventFlagsWait", 3 }, { "osThreadFlagsWait", 2 },
};

typedef struct {
    FileIndex *index;
    size_t function;
    const bool *leaves;     /* per function: ends a critical section */
    bool critical;
    size_t exits;           /* how many ways out were seen so far */
} CriticalWalk;

static bool _is_enter(const char *name, bool is_call)
{
    static const char *const names[] = { "taskENTER_CRITICAL", "portENTER_CRITICAL" };
    (void)is_call;
    return name_in(name, names, COUNT_OF(names));
}

/* taskEXIT_CRITICAL(), but also board_unlock() or irq->release() */
static bool _is_exit(const char *name, bool is_call)
{
    static const char *const words[] = { "exit", "unlock", "leave", "release" };
    (void)is_call;
    return contains_word(name, words, COUNT_OF(words));
}

static bool _enters(const FileIndex *index, const CallSite *site)
{
    return _is_enter(site->api, true) ||
           (site->is_macro && site->target < 0 && macro_has_word(index, site->name, _is_enter) &&
            !macro_has_word(index, site->name, _is_exit));
}

static bool _leaves(const FileIndex *index, const bool *leaves, const CallSite *site)
{
    if (site->target >= 0) return leaves[site->target];
    const char *name = site->name || site->node->type != CIOPT_NODE_CALL
        ? site->name : site->node->data.call.name;
    return _is_exit(name, true) || (site->is_macro && macro_has_word(index, site->name, _is_exit));
}

static bool _can_block(const CriticalWalk *w, const CallSite *site)
{
    for (size_t i = 0; site->api && i < COUNT_OF(_blocking); i++)
        if (strcmp(site->api, _blocking[i].name) == 0)
            return _blocking[i].timeout == ALWAYS ||
                   is_nonzero_argument(&w->index->functions[w->function], site->call,
                                       _blocking[i].timeout);
    return false;
}

static CallSite _resolve(const CriticalWalk *w, const CioptNode *node)
{
    return resolve_call(w->index, &w->index->functions[w->function], node);
}

static void _leave(CriticalWalk *w)
{
    w->critical = false;
    w->exits++;
}

static void _check_call(CriticalWalk *w, const CioptNode *node)
{
    CallSite site = _resolve(w, node);
    if (_leaves(w->index, w->leaves, &site)) {
        _leave(w);
    } else if (w->critical && _can_block(w, &site)) {
        char description[256];
        snprintf(description, sizeof(description),
                 "%s() can block inside a critical section", site.api);
        report_finding(w->index, w->function, "blocking_in_critical", PATTERN_CRITICAL,
                       node->lineno, node->end_lineno, description,
                       "Leave the critical section before waiting.", NULL);
    }
}

static void _walk(CioptNode *node, void *ctx);

/* An enter counts until the end of its block. An exit anywhere inside also
 * counts for the blocks around it. */
static void _walk_block(CriticalWalk *w, const CioptNodeList *stmts)
{
    bool outer = w->critical;
    size_t exits = w->exits;
    for (size_t i = 0; i < stmts->count; i++) {
        CioptNode *stmt = stmts->nodes[i];
        const CioptNode *expr = stmt->type == CIOPT_NODE_EXPR_STMT ? stmt->data.expr_stmt.expr : NULL;
        if (expr && (expr->type == CIOPT_NODE_CALL || expr->type == CIOPT_NODE_IDENTIFIER)) {
            CallSite site = _resolve(w, expr);
            if (_enters(w->index, &site)) {
                w->critical = true;
                continue;
            }
        }
        _walk(stmt, w);
        if (w->critical && ciopt_never_continues(stmt)) w->critical = false;
    }
    w->critical = outer && w->exits == exits;
}

/* Code whose condition is not known to allow it: only the exits in it count. */
static void _walk_part(CriticalWalk *w, CioptNode *node, bool runs)
{
    bool critical = w->critical;
    size_t exits = w->exits;
    if (!runs) w->critical = false;
    if (node) _walk(node, w);
    w->critical = critical && w->exits == exits;
}

static void _walk_choice(CriticalWalk *w, CioptNode *condition, CioptNode *yes, CioptNode *no)
{
    if (condition) _walk(condition, w);
    bool critical = w->critical;
    Value value = { VALUE_UNKNOWN, 0 };
    if (condition) value = evaluate(&w->index->functions[w->function], condition);
    bool may_run = value.kind != VALUE_UNPROVEN, known = value.kind == VALUE_KNOWN;
    _walk_part(w, yes, may_run && !(known && !value.number));
    bool still_critical = w->critical;
    w->critical = critical;
    _walk_part(w, no, may_run && !(known && value.number));
    w->critical = w->critical && still_critical;
}

static void _walk(CioptNode *node, void *ctx)
{
    CriticalWalk *w = (CriticalWalk *)ctx;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return;
        case CIOPT_NODE_BLOCK:
            _walk_block(w, &node->data.block.stmts);
            return;
        case CIOPT_NODE_IF:
            _walk_choice(w, node->data.if_stmt.condition, node->data.if_stmt.then_body,
                         node->data.if_stmt.else_body);
            return;
        case CIOPT_NODE_TERNARY:
            _walk_choice(w, node->data.ternary.condition, node->data.ternary.then_expr,
                         node->data.ternary.else_expr);
            return;
        case CIOPT_NODE_BINARY_OP: {
            const char *op = node->data.binary_op.op;
            bool is_and = op && strcmp(op, "&&") == 0;
            if (!is_and && !(op && strcmp(op, "||") == 0)) break;
            CioptNode *right = node->data.binary_op.right;
            _walk_choice(w, node->data.binary_op.left, is_and ? right : NULL, is_and ? NULL : right);
            return;
        }
        case CIOPT_NODE_WHILE:
            _walk_choice(w, node->data.loop.condition, node->data.loop.body, NULL);
            return;
        case CIOPT_NODE_LABEL:
            _leave(w);      /* a goto may come from outside the section */
            break;
        case CIOPT_NODE_CALL:
        case CIOPT_NODE_IDENTIFIER:
            _check_call(w, node);
            break;
        default:
            break;
    }
    ciopt_node_visit_children(node, _walk, w);
}

/* Mark every function that ends a critical section, itself or through others.
 * A name stands for all its definitions, because a call may mean any. */
static void _find_leaving(const FileIndex *index, bool *leaves)
{
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < index->count; i++) {
            const EmbeddedFunction *function = &index->functions[i];
            int name = find_function(index, function->name);
            for (size_t c = 0; !leaves[name] && c < function->call_count; c++)
                if (_leaves(index, leaves, &index->calls[function->first_call + c]))
                    leaves[name] = changed = true;
        }
    }
}

void check_critical_sections(FileIndex *index)
{
    bool any = false;
    for (size_t i = 0; !any && i < index->call_count; i++) any = _enters(index, &index->calls[i]);
    if (!any) return;
    bool *leaves = (bool *)calloc(index->count, sizeof(bool));
    if (!leaves) { index->failed = true; return; }
    _find_leaving(index, leaves);
    for (size_t i = 0; i < index->count; i++) {
        CriticalWalk walk = { index, i, leaves, false, 0 };
        CioptNode *body = index->functions[i].node->data.func_def.body;
        if (body) _walk(body, &walk);
    }
    free(leaves);
}
