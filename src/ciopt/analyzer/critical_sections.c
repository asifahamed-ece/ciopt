#include "embedded_index.h"
#include "control_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NO_TIMEOUT ((size_t)-1)

/* Calls that can wait, and which argument is the timeout. */
static const struct { const char *name; size_t timeout; } _blocking[] = {
    { "vTaskDelay", NO_TIMEOUT }, { "vTaskDelayUntil", NO_TIMEOUT },
    { "xTaskDelayUntil", NO_TIMEOUT }, { "osDelay", NO_TIMEOUT }, { "osDelayUntil", NO_TIMEOUT },
    { "ulTaskNotifyTake", 1 }, { "ulTaskNotifyTakeIndexed", 2 },
    { "xTaskNotifyWait", 3 }, { "xTaskNotifyWaitIndexed", 4 },
    { "xEventGroupWaitBits", 4 }, { "xEventGroupSync", 3 },
    { "xQueueSend", 2 }, { "xQueueSendToBack", 2 }, { "xQueueSendToFront", 2 },
    { "xQueueReceive", 2 }, { "xQueuePeek", 2 }, { "xQueueSelectFromSet", 1 },
    { "xSemaphoreTake", 1 }, { "xSemaphoreTakeRecursive", 1 },
    { "xStreamBufferSend", 3 }, { "xStreamBufferReceive", 3 },
    { "xMessageBufferSend", 3 }, { "xMessageBufferReceive", 3 },
    { "osSemaphoreAcquire", 1 }, { "osMessageQueuePut", 3 }, { "osMessageQueueGet", 3 },
};

typedef struct {
    FileIndex *index;
    size_t function;
    size_t next_call;
    const bool *leaves;     /* per function: ends a critical section */
    bool critical;
    size_t exits;           /* how many ways out were seen so far */
} CriticalWalk;

static bool _is_enter(const CallSite *site)
{
    static const char *const names[] = { "taskENTER_CRITICAL", "portENTER_CRITICAL" };
    return site->target < 0 && name_in(site->name, names, COUNT_OF(names));
}

static bool _is_exit(const CioptNode *call)
{
    return call->data.call.name && strstr(call->data.call.name, "EXIT_CRITICAL");
}

static bool _can_block(const CriticalWalk *w, const CallSite *site)
{
    const CioptNodeList *args = &site->node->data.call.args;
    for (size_t i = 0; site->name && site->target < 0 && i < COUNT_OF(_blocking); i++) {
        size_t timeout = _blocking[i].timeout;
        if (strcmp(site->name, _blocking[i].name) != 0) continue;
        if (timeout == NO_TIMEOUT) return true;
        if (args->count <= timeout) return false;
        Value value = evaluate(&w->index->functions[w->function], NULL, args->nodes[timeout]);
        return value.kind != VALUE_KNOWN || value.number != 0;
    }
    return false;
}

static CallSite *_find_site(CriticalWalk *w, const CioptNode *node)
{
    const EmbeddedFunction *function = &w->index->functions[w->function];
    CallSite *calls = w->index->calls + function->first_call;
    while (w->next_call < function->call_count && calls[w->next_call].node != node) w->next_call++;
    return w->next_call < function->call_count ? &calls[w->next_call++] : NULL;
}

static void _leave(CriticalWalk *w)
{
    w->critical = false;
    w->exits++;
}

static void _check_call(CriticalWalk *w, const CioptNode *node)
{
    const CallSite *site = _find_site(w, node);
    if (!site) return;
    if (_is_exit(node) || (site->target >= 0 && w->leaves[site->target])) {
        _leave(w);
    } else if (w->critical && _can_block(w, site)) {
        char description[256];
        snprintf(description, sizeof(description),
                 "%s() can block inside a critical section", site->name);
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
        size_t before = w->next_call;
        if (expr && expr->type == CIOPT_NODE_CALL) {
            const CallSite *site = _find_site(w, expr);
            if (site && _is_enter(site)) {
                w->critical = true;
                continue;
            }
            w->next_call = before;
        }
        _walk(stmt, w);
        if (w->critical && ciopt_never_continues(stmt)) w->critical = false;
    }
    w->critical = outer && w->exits == exits;
}

static void _walk_if(CriticalWalk *w, const CioptNode *node)
{
    if (node->data.if_stmt.condition) _walk(node->data.if_stmt.condition, w);
    bool critical = w->critical;
    size_t exits = w->exits;
    if (node->data.if_stmt.then_body) _walk(node->data.if_stmt.then_body, w);
    w->critical = critical;
    if (node->data.if_stmt.else_body) _walk(node->data.if_stmt.else_body, w);
    w->critical = critical && w->exits == exits;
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
            _walk_if(w, node);
            return;
        case CIOPT_NODE_LABEL:
            _leave(w);      /* a goto may come from outside the section */
            break;
        case CIOPT_NODE_CALL:
            _check_call(w, node);
            break;
        default:
            break;
    }
    ciopt_node_visit_children(node, _walk, w);
}

static bool _has_call(const FileIndex *index, const EmbeddedFunction *function, bool enter)
{
    for (size_t i = 0; i < function->call_count; i++) {
        const CallSite *site = &index->calls[function->first_call + i];
        if (enter ? _is_enter(site) : _is_exit(site->node)) return true;
    }
    return false;
}

/* Marked for every definition of the name, because a call may mean any. */
static void _mark_leaving(const FileIndex *index, bool *leaves)
{
    for (size_t i = 0; i < index->count; i++) {
        if (!_has_call(index, &index->functions[i], false)) continue;
        leaves[i] = true;
        int first = find_function(index, index->functions[i].name);
        if (first >= 0) leaves[first] = true;       /* the one that calls refer to */
    }
}

void check_critical_sections(FileIndex *index)
{
    bool *leaves = (bool *)calloc(index->count, sizeof(bool));
    if (!leaves) { index->failed = true; return; }
    _mark_leaving(index, leaves);
    for (size_t i = 0; i < index->count; i++) {
        if (!_has_call(index, &index->functions[i], true)) continue;
        CriticalWalk walk = { index, i, 0, leaves, false, 0 };
        CioptNode *body = index->functions[i].node->data.func_def.body;
        if (body) _walk(body, &walk);
    }
    free(leaves);
}
