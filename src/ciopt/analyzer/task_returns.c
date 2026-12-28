#include "embedded_index.h"
#include "control_flow.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Passes over the file, or over one function for its labels. What is not
 * settled by then is treated as code that never returns. */
#define MAX_PASSES 20

typedef struct {
    FileIndex *index;
    const EmbeddedFunction *function;
    const CallStep *stopped;    /* a call that is taken as one that never returns, or NULL */
    const bool *returns;        /* per function: its end can be reached */
    const bool *finishes;       /* the same, but a last call to an outside function may
                                 * never return; NULL while returns is worked out */
    bool has_loop;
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

static bool _is_noreturn(const char *name, bool is_call)
{
    static const char *const names[] = {
        "vTaskDelete", "osThreadExit", "osThreadTerminate", "pthread_exit",
        "exit", "_exit", "_Exit", "abort", "quick_exit", "longjmp",
        "NVIC_SystemReset", "HAL_NVIC_SystemReset", "Error_Handler",
        "esp_restart", "esp_system_abort", "esp_deep_sleep", "esp_deep_sleep_start",
        "__builtin_unreachable",
    };
    return is_call && name_in(name, names, COUNT_OF(names));
}

static bool _is_call_to(const Flow *flow, const CallSite *site, const CallStep *step)
{
    if (!step) return false;
    if (step->name) return site->api && strcmp(site->api, step->name) == 0;
    for (int i = site->target; i >= 0; i = flow->index->functions[i].next_same)
        if (i == step->target) return true;
    return false;
}

static bool _calls_noreturn(CioptNode *node, void *ctx)
{
    /* vTaskSuspend(NULL) stops this task; assert(0) stops everything */
    static const char *const if_zero[] = { "vTaskSuspend", "configASSERT", "assert" };
    const Flow *flow = (const Flow *)ctx;
    if (node->type != CIOPT_NODE_CALL && node->type != CIOPT_NODE_IDENTIFIER) return false;
    CallSite site = resolve_call(flow->index, flow->function, node);
    if (name_in(site.api, if_zero, COUNT_OF(if_zero)) && site.call->data.call.args.count == 1) {
        Value value = evaluate(flow->function, site.call->data.call.args.nodes[0]);
        return value.kind == VALUE_KNOWN && value.number == 0;
    }
    if (_is_call_to(flow, &site, flow->stopped)) return true;
    if (site.api) return _is_noreturn(site.api, true) || hashmap_contains(flow->index->noreturns, site.api);
    if (site.target < 0) return site.is_macro && macro_has_word(flow->index, site.name, _is_noreturn);
    for (int i = site.target; i >= 0; i = flow->index->functions[i].next_same)
        if (!flow->returns[i]) return true;
    return false;
}

static bool _comes_back(const char *name)
{
    static const char *const names[] = {
        "ESP_LOG*", "ESP_EARLY_LOG*", "ESP_DRAM_LOG*", "ESP_ERROR_CHECK*", "UNUSED", "__HAL_*", "HAL_*",
        "printf", "fprintf", "puts", "putchar", "fflush", "free", "memset", "memcpy", "gpio_*",
        "xQueue*", "vQueue*", "xSemaphore*", "vSemaphore*", "xTask*", "vTaskDelay*", "vTaskResume",
        "xEventGroup*", "vEventGroup*", "xStreamBuffer*", "vStreamBuffer*", "xMessageBuffer*",
        "vMessageBuffer*", "xTimer*", "vPortFree", "osDelay*", "osMessageQueue*", "osSemaphore*",
        "osMutex*", "osEventFlags*", "osThreadFlags*", "taskENTER_CRITICAL*", "taskEXIT_CRITICAL*",
        "portENTER_CRITICAL*", "portEXIT_CRITICAL*",
    };
    for (size_t i = 0; i < COUNT_OF(names); i++)
        if (matches_name(names[i], name)) return true;
    return false;
}

/* A name that may well be an endless loop or the end of the task: APP_EXIT,
 * app_main_loop. Anything in capitals may be a macro that does the same. */
static bool _is_doubtful(const char *name, bool is_call)
{
    static const char *const words[] = {
        "loop", "forever", "exit", "restart", "reboot", "panic", "abort", "_run", "_main",
    };
    if (!is_call || _comes_back(name)) return false;
    if (contains_word(name, words, COUNT_OF(words))) return true;
    while (*name && !islower((unsigned char)*name)) name++;
    return !*name;
}

static bool _is_doubtful_in_macro(const char *word, bool is_call)
{
    static const char *const keywords[] = { "for", "while", "goto", "return" };
    return name_in(word, keywords, COUNT_OF(keywords)) || _is_doubtful(word, is_call);
}

/* Where a statement is in the function */
typedef enum { PLACE_INSIDE, PLACE_TOP, PLACE_LAST } Place;

/* A statement that calls something this file does not show, by such a name,
 * through a pointer, or as the last thing the function does. */
static bool _may_not_return(const Flow *flow, const CioptNode *stmt, Place place)
{
    const CioptNode *call = stmt->type == CIOPT_NODE_EXPR_STMT ? stmt->data.expr_stmt.expr :
                            stmt->type == CIOPT_NODE_VARIABLE_DECL ? stmt->data.var_decl.init : NULL;
    call = without_casts(call);
    while (call && call->type == CIOPT_NODE_ASSIGNMENT)
        call = without_casts(call->data.assignment.value);
    if (!call || (call->type != CIOPT_NODE_CALL && call->type != CIOPT_NODE_IDENTIFIER)) return false;
    CallSite site = resolve_call(flow->index, flow->function, call);
    if (!site.name) return call->type == CIOPT_NODE_CALL;
    bool ends = flow->finishes && place == PLACE_LAST;
    if (site.target >= 0) return ends && !flow->finishes[site.target];
    if (site.api) return _is_doubtful(site.api, true) || (ends && !flow->has_loop && !_comes_back(site.api));
    return _is_doubtful(site.name, true) ||
           macro_has_word(flow->index, site.name, _is_doubtful_in_macro);
}

/* =========================================================================
 * Can control get past a statement?
 * ========================================================================= */

static bool _flow(Flow *flow, CioptNode *node, bool live, Place place);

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
    bool repeats = _flow(flow, ciopt_loop_body(loop), live, PLACE_INSIDE) || flow->continues;
    bool tested = repeats || (live && loop->type != CIOPT_NODE_DO_WHILE);
    bool after = flow->breaks || (tested && can_fail);
    flow->breaks = breaks;
    flow->continues = continues;
    return after;
}

static bool _flow_switch(Flow *flow, CioptNode *node, bool live, Place place)
{
    bool breaks = flow->breaks, outer_live = flow->switch_live, has_default = flow->has_default;
    flow->breaks = flow->has_default = false;
    flow->switch_live = live;
    bool after = _flow(flow, node->data.switch_stmt.body, false, place);
    after = after || flow->breaks || (live && !flow->has_default);
    flow->breaks = breaks;
    flow->switch_live = outer_live;
    flow->has_default = has_default;
    return after;
}

/* A call that may not return counts at the top level of the function, and
 * where nothing but a break or a return follows it. */
static bool _flow_block(Flow *flow, const CioptNode *block, bool live, Place place)
{
    const CioptNodeList *stmts = &block->data.block.stmts;
    bool is_top = block == flow->function->node->data.func_def.body;
    for (size_t i = 0; i < stmts->count; i++) {
        CioptNodeType next = i + 1 < stmts->count ? stmts->nodes[i + 1]->type : CIOPT_NODE_NULL;
        Place inner = is_top ? PLACE_TOP : PLACE_INSIDE;
        if (next == CIOPT_NODE_RETURN) inner = PLACE_LAST;
        else if (next == CIOPT_NODE_NULL || next == CIOPT_NODE_BREAK ||
                 stmts->nodes[i]->type == CIOPT_NODE_CASE) inner = place;
        live = _flow(flow, stmts->nodes[i], live, inner);
    }
    return live;
}

static bool _flow_if(Flow *flow, CioptNode *node, bool live, Place place)
{
    CioptNode *condition = node->data.if_stmt.condition;
    if (live && condition && ciopt_any_node(condition, _calls_noreturn, flow)) live = false;
    Value value = { VALUE_UNPROVEN, 0 };
    if (condition) value = evaluate(flow->function, condition);
    bool known = value.kind == VALUE_KNOWN;
    bool yes = _flow(flow, node->data.if_stmt.then_body, live && !(known && !value.number), place);
    bool no = _flow(flow, node->data.if_stmt.else_body, live && !(known && value.number), place);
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

static bool _flow(Flow *flow, CioptNode *node, bool live, Place place)
{
    if (!node) return live;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return live;
        case CIOPT_NODE_BLOCK:
            return _flow_block(flow, node, live, place);
        case CIOPT_NODE_IF:
            return _flow_if(flow, node, live, place);
        case CIOPT_NODE_FOR:
        case CIOPT_NODE_WHILE:
        case CIOPT_NODE_DO_WHILE:
            return _flow_loop(flow, node, live);
        case CIOPT_NODE_SWITCH:
            return _flow_switch(flow, node, live, place);
        case CIOPT_NODE_CASE:
            if (!node->data.case_stmt.value) flow->has_default = true;
            return _flow(flow, node->data.case_stmt.body, live || flow->switch_live, place);
        case CIOPT_NODE_LABEL:
            live = live || hashmap_contains(flow->labels, node->data.label.name);
            return _flow(flow, node->data.label.body, live, place);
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
            return place == PLACE_INSIDE || !_may_not_return(flow, node, place);
    }
}

static bool _is_loop(CioptNode *node, void *ctx)
{
    (void)ctx;
    return ciopt_node_is_loop(node->type);
}

/* The line where the function returns, or 0 if that is not proven. */
static int _return_line(FileIndex *index, size_t i, const bool *returns, const bool *finishes,
                        const CallStep *stopped)
{
    const EmbeddedFunction *function = &index->functions[i];
    CioptNode *body = function->node->data.func_def.body;
    if (function->node->data.func_def.has_syntax_error || !body ||
        function->node->data.func_def.is_noreturn) return 0;

    Flow flow = { 0 };
    flow.index = index;
    flow.function = function;
    flow.stopped = stopped;
    flow.returns = returns;
    flow.finishes = finishes;
    flow.has_loop = ciopt_any_node(body, _is_loop, NULL);
    int line = 0;
    for (int pass = 0; pass < MAX_PASSES; pass++) {
        flow.return_line = 0;
        flow.found_label = false;
        bool after = _flow(&flow, body, true, PLACE_LAST);
        if (flow.found_label && !flow.failed) continue;
        line = flow.return_line ? flow.return_line : after ? function->node->end_lineno : 0;
        break;
    }
    if (flow.failed) index->failed = true;
    hashmap_free(flow.labels, NULL);
    return line;
}

/* Fill in finishes, or returns if finishes is NULL. */
static void _find_returning(FileIndex *index, bool *returns, bool *finishes)
{
    bool *result = finishes ? finishes : returns;
    bool changed = true;
    for (int pass = 0; changed && pass < MAX_PASSES && !index->failed; pass++) {
        changed = false;
        for (size_t i = 0; i < index->count; i++) {
            if (result[i] || !_return_line(index, i, returns, finishes, NULL)) continue;
            result[i] = changed = true;
        }
    }
}

/* =========================================================================
 * Task functions
 * ========================================================================= */

static const FunctionTaker _creators[] = {
    { "xTaskCreate", 0 }, { "xTaskCreateStatic", 0 }, { "xTaskCreatePinnedToCore", 0 },
    { "xTaskCreateStaticPinnedToCore", 0 },
};

typedef struct {
    FileIndex *index;
    FileCalls *calls;
    bool *returns;
    bool *finishes;
    bool *is_wanted;            /* a task may depend on it */
    bool *is_done;
} Scan;

static void _note_task(const char *name, void *ctx)
{
    Scan *s = (Scan *)ctx;
    int function = find_function(s->index, name);
    if (function < 0 && call_names_add(&s->calls->tasks, &s->calls->task_count, name) < 0)
        s->index->failed = true;
    for (; function >= 0; function = s->index->functions[function].next_same)
        s->calls->functions[function].is_task = true;
}

/* A task takes one parameter. Another file may start any function that does. */
static bool _may_be_task(const Scan *s, size_t i)
{
    const CioptNode *params = s->index->functions[i].node->data.func_def.params;
    return s->calls->functions[i].is_task ||
           (s->calls->functions[i].is_visible && params && params->data.block.stmts.count == 1);
}

/* The calls that keep the function from returning if they do not come back.
 * Whether they do may only be known when all files have been read. */
static void _note_must_return(Scan *s, size_t i)
{
    FunctionCalls *to = &s->calls->functions[i];
    const bool *finishes = to->return_line ? s->finishes : NULL;
    for (size_t c = 0; c < to->callees.count && !s->index->failed; c++) {
        const CallStep *step = &to->callees.items[c];
        if (step->name && _comes_back(step->name)) continue;
        if (_return_line(s->index, i, s->returns, finishes, step)) continue;
        if (!call_list_add(&to->must_return, *step)) s->index->failed = true;
        for (int t = step->target; t >= 0; t = s->index->functions[t].next_same) s->is_wanted[t] = true;
    }
}

static void _describe_tasks(Scan *s)
{
    size_t count = s->index->count;
    bool changed = true;
    _find_returning(s->index, s->returns, NULL);
    _find_returning(s->index, s->returns, s->finishes);
    for (size_t i = 0; i < count; i++) {
        FunctionCalls *to = &s->calls->functions[i];
        bool may_be_task = _may_be_task(s, i);
        s->is_wanted[i] = may_be_task || to->is_visible;
        to->comes_back = s->returns[i];
        if (may_be_task && s->finishes[i])
            to->return_line = _return_line(s->index, i, s->returns, s->finishes, NULL);
    }
    while (changed && !s->index->failed) {
        changed = false;
        for (size_t i = 0; i < count; i++) {
            if (!s->is_wanted[i] || s->is_done[i]) continue;
            s->is_done[i] = changed = true;
            if (s->returns[i]) _note_must_return(s, i);
        }
    }
}

void summarize_tasks(FileIndex *index, FileCalls *calls)
{
    Scan s = { .index = index, .calls = calls };
    s.returns = (bool *)calloc(index->count + 1, sizeof(bool));
    s.finishes = (bool *)calloc(index->count + 1, sizeof(bool));
    s.is_wanted = (bool *)calloc(index->count + 1, sizeof(bool));
    s.is_done = (bool *)calloc(index->count + 1, sizeof(bool));
    if (s.returns && s.finishes && s.is_wanted && s.is_done) {
        find_passed_names(index, _creators, COUNT_OF(_creators), _note_task, &s);
        _describe_tasks(&s);
    } else {
        index->failed = true;
    }
    free(s.returns);
    free(s.finishes);
    free(s.is_wanted);
    free(s.is_done);
}
