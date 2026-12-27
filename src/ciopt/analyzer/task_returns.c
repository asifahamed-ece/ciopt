#include "embedded_index.h"
#include "control_flow.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Passes over the file, or over one function for its labels. What is not
 * settled by then is treated as code that never returns. */
#define MAX_PASSES 20

typedef struct {
    const FileIndex *index;
    const EmbeddedFunction *function;
    const bool *returns;        /* per function: its end can be reached */
    HashMap *labels;            /* labels that a reachable goto names */
    bool found_label;
    bool failed;
    bool breaks;                /* seen in the innermost loop or switch */
    bool continues;
    bool switch_live;
    bool has_default;
    int return_line;            /* first reachable return, or 0 */
} Flow;

/* =========================================================================
 * Calls that do not come back
 * ========================================================================= */

static bool _calls_noreturn(CioptNode *node, void *ctx)
{
    static const char *const names[] = {
        "vTaskDelete", "osThreadExit", "osThreadTerminate", "pthread_exit",
        "exit", "_exit", "_Exit", "abort", "quick_exit", "longjmp",
        "NVIC_SystemReset", "HAL_NVIC_SystemReset", "Error_Handler",
        "esp_restart", "esp_system_abort", "esp_deep_sleep", "esp_deep_sleep_start",
        "__builtin_unreachable",
    };
    static const char *const if_zero[] = { "vTaskSuspend", "configASSERT", "assert" };
    const Flow *flow = (const Flow *)ctx;
    if (node->type != CIOPT_NODE_CALL || node->data.call.callee || !node->data.call.name ||
        is_local(flow->function, node->data.call.name)) return false;
    int target = find_function(flow->index, node->data.call.name);
    /* vTaskSuspend(NULL) stops this task; assert(0) stops everything */
    if (target < 0 && name_in(node->data.call.name, if_zero, COUNT_OF(if_zero)) &&
        node->data.call.args.count == 1) {
        Value value = evaluate(flow->function, node->data.call.args.nodes[0]);
        return value.kind == VALUE_KNOWN && value.number == 0;
    }
    if (target < 0) return name_in(node->data.call.name, names, COUNT_OF(names));
    for (; target >= 0; target = flow->index->functions[target].next_same)
        if (!flow->returns[target]) return true;
    return false;
}

/* A call to something this file does not show, which may be an endless loop or
 * the end of the task: ops->run(), APP_EXIT(), app_main_loop() */
static bool _may_not_return(const Flow *flow, const CioptNode *stmt)
{
    static const char *const harmless[] = {
        "ESP_LOG", "ESP_EARLY_LOG", "ESP_DRAM_LOG", "ESP_ERROR_CHECK", "UNUSED", "__HAL_",
    };
    static const char *const words[] = {
        "loop", "forever", "exit", "restart", "reboot", "panic", "abort", "_run", "_main",
    };
    const CioptNode *call = stmt->type == CIOPT_NODE_EXPR_STMT ? stmt->data.expr_stmt.expr :
                            stmt->type == CIOPT_NODE_VARIABLE_DECL ? stmt->data.var_decl.init : NULL;
    call = without_casts(call);
    while (call && call->type == CIOPT_NODE_ASSIGNMENT)
        call = without_casts(call->data.assignment.value);
    if (!call || call->type != CIOPT_NODE_CALL || !call->data.call.name) return false;
    const char *name = call->data.call.name;
    if (call->data.call.callee || is_local(flow->function, name) ||
        hashmap_contains(flow->index->globals, name)) return true;
    if (find_function(flow->index, name) >= 0 || strstr(name, "EXIT_CRITICAL")) return false;
    for (size_t i = 0; i < COUNT_OF(harmless); i++)
        if (strncmp(name, harmless[i], strlen(harmless[i])) == 0) return false;
    bool is_upper = true;
    for (const char *p = name; *p; p++) {
        if (islower((unsigned char)*p)) is_upper = false;
        for (size_t i = 0; i < COUNT_OF(words); i++) {
            size_t n = 0;
            while (words[i][n] && tolower((unsigned char)p[n]) == words[i][n]) n++;
            if (!words[i][n]) return true;
        }
    }
    return is_upper;
}

/* =========================================================================
 * Can control get past a statement?
 * ========================================================================= */

static bool _flow(Flow *flow, CioptNode *node, bool live, bool last);

static bool _waits_forever(CioptNode *node, void *ctx)
{
    static const char *const names[] = { "portMAX_DELAY", "osWaitForever" };
    (void)ctx;
    return node->type == CIOPT_NODE_IDENTIFIER &&
           name_in(node->data.identifier.name, names, COUNT_OF(names));
}

/* Can the loop end because its condition is false? */
static bool _condition_can_fail(const Flow *flow, const CioptNode *loop)
{
    CioptNode *condition = ciopt_loop_condition(loop);
    if (!condition) return loop->type != CIOPT_NODE_FOR;
    const CioptNode *plain = without_casts(condition);
    if (plain && plain->type == CIOPT_NODE_IDENTIFIER &&
        is_unchanged_local(flow->function, plain->data.identifier.name)) return false;
    Value value = evaluate(flow->function, condition);
    if (value.kind == VALUE_KNOWN) return value.number == 0;
    return value.kind == VALUE_UNKNOWN && !ciopt_any_node(condition, _waits_forever, NULL);
}

static bool _flow_loop(Flow *flow, CioptNode *loop, bool live)
{
    bool breaks = flow->breaks, continues = flow->continues;
    flow->breaks = flow->continues = false;
    bool can_fail = _condition_can_fail(flow, loop);
    bool repeats = _flow(flow, ciopt_loop_body(loop), live, false) || flow->continues;
    bool tested = repeats || (live && loop->type != CIOPT_NODE_DO_WHILE);
    bool after = flow->breaks || (tested && can_fail);
    flow->breaks = breaks;
    flow->continues = continues;
    return after;
}

static bool _flow_switch(Flow *flow, CioptNode *node, bool live)
{
    bool breaks = flow->breaks, outer_live = flow->switch_live, has_default = flow->has_default;
    flow->breaks = flow->has_default = false;
    flow->switch_live = live;
    bool after = _flow(flow, node->data.switch_stmt.body, false, false);
    after = after || flow->breaks || (live && !flow->has_default);
    flow->breaks = breaks;
    flow->switch_live = outer_live;
    flow->has_default = has_default;
    return after;
}

/* A call that may not return counts at the top level of the function, and
 * where nothing but a return follows it. */
static bool _flow_block(Flow *flow, const CioptNode *block, bool live, bool last)
{
    const CioptNodeList *stmts = &block->data.block.stmts;
    bool is_top = block == flow->function->node->data.func_def.body;
    for (size_t i = 0; i < stmts->count; i++) {
        bool ends = is_top || (i + 1 == stmts->count
            ? last : stmts->nodes[i + 1]->type == CIOPT_NODE_RETURN);
        live = _flow(flow, stmts->nodes[i], live, ends);
    }
    return live;
}

static bool _flow_if(Flow *flow, CioptNode *node, bool live, bool last)
{
    CioptNode *condition = node->data.if_stmt.condition;
    if (live && condition && ciopt_any_node(condition, _calls_noreturn, flow)) live = false;
    Value value = { VALUE_UNPROVEN, 0 };
    if (condition) value = evaluate(flow->function, condition);
    bool known = value.kind == VALUE_KNOWN;
    bool yes = _flow(flow, node->data.if_stmt.then_body, live && !(known && !value.number), last);
    bool no = _flow(flow, node->data.if_stmt.else_body, live && !(known && value.number), last);
    /* With #if, nobody says which half is compiled: both have to go on */
    return value.kind == VALUE_UNPROVEN ? yes && no : yes || no;
}

static void _reach_label(Flow *flow, const char *name)
{
    if (!name || hashmap_contains(flow->labels, name)) return;
    if (!flow->labels) flow->labels = hashmap_create(0);
    if (hashmap_put(flow->labels, name, flow) != 0) flow->failed = true;
    flow->found_label = true;
}

static bool _flow(Flow *flow, CioptNode *node, bool live, bool last)
{
    if (!node) return live;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return live;
        case CIOPT_NODE_BLOCK:
            return _flow_block(flow, node, live, last);
        case CIOPT_NODE_IF:
            return _flow_if(flow, node, live, last);
        case CIOPT_NODE_FOR:
        case CIOPT_NODE_WHILE:
        case CIOPT_NODE_DO_WHILE:
            return _flow_loop(flow, node, live);
        case CIOPT_NODE_SWITCH:
            return _flow_switch(flow, node, live);
        case CIOPT_NODE_CASE:
            if (!node->data.case_stmt.value) flow->has_default = true;
            return _flow(flow, node->data.case_stmt.body, live || flow->switch_live, false);
        case CIOPT_NODE_LABEL:
            live = live || hashmap_contains(flow->labels, node->data.label.name);
            return _flow(flow, node->data.label.body, live, last);
        case CIOPT_NODE_BREAK:
            flow->breaks = flow->breaks || live;
            return false;
        case CIOPT_NODE_CONTINUE:
            flow->continues = flow->continues || live;
            return false;
        case CIOPT_NODE_GOTO:
            if (live) _reach_label(flow, node->data.goto_stmt.name);
            return false;
        case CIOPT_NODE_RETURN:
            if (live && !flow->return_line && !ciopt_any_node(node, _calls_noreturn, flow))
                flow->return_line = node->lineno;
            return false;
        default:
            if (!live || ciopt_any_node(node, _calls_noreturn, flow)) return false;
            return !(last && _may_not_return(flow, node));
    }
}

/* The line where the function returns, or 0 if that is not proven. */
static int _return_line(FileIndex *index, size_t i, const bool *returns)
{
    const EmbeddedFunction *function = &index->functions[i];
    CioptNode *body = function->node->data.func_def.body;
    if (function->node->data.func_def.has_syntax_error || !body) return 0;

    Flow flow = { 0 };
    flow.index = index;
    flow.function = function;
    flow.returns = returns;
    int line = 0;
    for (int pass = 0; pass < MAX_PASSES; pass++) {
        flow.return_line = 0;
        flow.found_label = false;
        bool after = _flow(&flow, body, true, true);
        if (flow.found_label && !flow.failed) continue;
        line = flow.return_line ? flow.return_line : after ? function->node->end_lineno : 0;
        break;
    }
    if (flow.failed) index->failed = true;
    hashmap_free(flow.labels, NULL);
    return line;
}

static void _find_returning(FileIndex *index, bool *returns)
{
    bool changed = true;
    for (int pass = 0; changed && pass < MAX_PASSES && !index->failed; pass++) {
        changed = false;
        for (size_t i = 0; i < index->count; i++) {
            if (returns[i] || !_return_line(index, i, returns)) continue;
            returns[i] = changed = true;
        }
    }
}

/* =========================================================================
 * Task functions
 * ========================================================================= */

static bool _mark_tasks(const FileIndex *index, bool *is_task)
{
    static const char *const creators[] = {
        "xTaskCreate", "xTaskCreateStatic", "xTaskCreatePinnedToCore",
        "xTaskCreateStaticPinnedToCore",
    };
    bool any = false;
    for (size_t f = 0; f < index->count; f++) {
        const EmbeddedFunction *function = &index->functions[f];
        for (size_t c = 0; c < function->call_count; c++) {
            const CallSite *site = &index->calls[function->first_call + c];
            const CioptNodeList *args = &site->node->data.call.args;
            if (site->target >= 0 || args->count == 0 ||
                !name_in(site->name, creators, COUNT_OF(creators))) continue;
            int task = referenced_function(index, function, args->nodes[0]);
            for (; task >= 0; task = index->functions[task].next_same) is_task[task] = any = true;
        }
    }
    return any;
}

void check_task_returns(FileIndex *index)
{
    bool *is_task = (bool *)calloc(index->count, sizeof(bool));
    bool *returns = (bool *)calloc(index->count, sizeof(bool));
    if (!is_task || !returns) {
        index->failed = true;
    } else if (_mark_tasks(index, is_task)) {
        _find_returning(index, returns);
        for (size_t i = 0; i < index->count; i++) {
            int line = is_task[i] ? _return_line(index, i, returns) : 0;
            if (line)
                report_finding(index, i, "task_returns", PATTERN_CRITICAL, line, line,
                               "This task function can return, which a FreeRTOS task must never do",
                               "Loop forever, or call vTaskDelete(NULL) before the function ends.", NULL);
        }
    }
    free(is_task);
    free(returns);
}
