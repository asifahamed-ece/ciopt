#include "embedded_index.h"
#include "handler_reach.h"
#include "control_flow.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TWINS 8
#define MAX_HANDLE_NAME 256

/* =========================================================================
 * Calls that do not belong in an interrupt
 * ========================================================================= */

#define ADVICE_WAIT "Wake a task from the interrupt and wait there instead."
#define ADVICE_TASK "Wake a task from the interrupt and make this call there."
#define ADVICE_CREATE "Create it in a task, or before the scheduler starts."
#define ADVICE_LATER "Set a flag or start a timer, and wait outside the interrupt."
#define ADVICE_PRINT "Print outside the interrupt."
#define ADVICE_BUFFER "Use a buffer allocated beforehand."
#define ADVICE_FREE "Free the memory outside the interrupt."
#define STALLS "keeps everything else waiting"
#define PRINTS "slow, and may wait for a lock"
#define USES_HEAP "slow, and the heap may be in use"

/* The names are patterns for matches_name(). */
static const struct {
    const char *name;
    const char *slow;           /* why it is slow, or NULL if it is forbidden */
    const char *advice;
} _calls[] = {
    { "xQueueSend", NULL, "Use xQueueSendFromISR() instead." },
    { "xQueueSendToBack", NULL, "Use xQueueSendToBackFromISR() instead." },
    { "xQueueSendToFront", NULL, "Use xQueueSendToFrontFromISR() instead." },
    { "xQueueOverwrite", NULL, "Use xQueueOverwriteFromISR() instead." },
    { "xQueueReceive", NULL, "Use xQueueReceiveFromISR() instead." },
    { "xQueuePeek", NULL, "Use xQueuePeekFromISR() instead." },
    { "xQueueSelectFromSet", NULL, "Use xQueueSelectFromSetFromISR() instead." },
    { "uxQueueMessagesWaiting", NULL, "Use uxQueueMessagesWaitingFromISR() instead." },
    { "xSemaphoreGive", NULL, "Use xSemaphoreGiveFromISR() instead." },
    { "xSemaphoreTake", NULL, "Use xSemaphoreTakeFromISR() instead." },
    { "uxSemaphoreGetCount", NULL, "Use uxSemaphoreGetCountFromISR() instead." },
    { "xTaskNotify", NULL, "Use xTaskNotifyFromISR() instead." },
    { "xTaskNotifyIndexed", NULL, "Use xTaskNotifyIndexedFromISR() instead." },
    { "xTaskNotifyGive", NULL, "Use vTaskNotifyGiveFromISR() instead." },
    { "xTaskNotifyGiveIndexed", NULL, "Use vTaskNotifyGiveIndexedFromISR() instead." },
    { "xTaskNotifyAndQuery", NULL, "Use xTaskNotifyAndQueryFromISR() instead." },
    { "xTaskNotifyAndQueryIndexed", NULL, "Use xTaskNotifyAndQueryIndexedFromISR() instead." },
    { "xEventGroupSetBits", NULL, "Use xEventGroupSetBitsFromISR() instead." },
    { "xEventGroupClearBits", NULL, "Use xEventGroupClearBitsFromISR() instead." },
    { "xEventGroupGetBits", NULL, "Use xEventGroupGetBitsFromISR() instead." },
    { "xTimerStart", NULL, "Use xTimerStartFromISR() instead." },
    { "xTimerStop", NULL, "Use xTimerStopFromISR() instead." },
    { "xTimerReset", NULL, "Use xTimerResetFromISR() instead." },
    { "xTimerChangePeriod", NULL, "Use xTimerChangePeriodFromISR() instead." },
    { "xTimerPendFunctionCall", NULL, "Use xTimerPendFunctionCallFromISR() instead." },
    { "xStreamBufferSend", NULL, "Use xStreamBufferSendFromISR() instead." },
    { "xStreamBufferReceive", NULL, "Use xStreamBufferReceiveFromISR() instead." },
    { "xMessageBufferSend", NULL, "Use xMessageBufferSendFromISR() instead." },
    { "xMessageBufferReceive", NULL, "Use xMessageBufferReceiveFromISR() instead." },
    { "vTaskResume", NULL, "Use xTaskResumeFromISR() instead." },
    { "vTaskDelay", NULL, ADVICE_WAIT },
    { "vTaskDelayUntil", NULL, ADVICE_WAIT },
    { "xTaskDelayUntil", NULL, ADVICE_WAIT },
    { "xTaskAbortDelay", NULL, ADVICE_TASK },
    { "ulTaskNotifyTake", NULL, ADVICE_WAIT },
    { "ulTaskNotifyTakeIndexed", NULL, ADVICE_WAIT },
    { "xTaskNotifyWait", NULL, ADVICE_WAIT },
    { "xTaskNotifyWaitIndexed", NULL, ADVICE_WAIT },
    { "xEventGroupWaitBits", NULL, ADVICE_WAIT },
    { "xEventGroupSync", NULL, ADVICE_WAIT },
    { "vTaskSuspend", NULL, ADVICE_TASK },
    { "vTaskSuspendAll", NULL, "Use taskENTER_CRITICAL_FROM_ISR() to protect shared data." },
    { "xTaskResumeAll", NULL, "Use taskEXIT_CRITICAL_FROM_ISR() to end a critical section." },
    { "vTaskDelete", NULL, ADVICE_TASK },
    { "xQueueReset", NULL, ADVICE_TASK },
    { "vTaskPrioritySet", NULL, ADVICE_TASK },
    { "xTaskCreate*", NULL, ADVICE_CREATE },
    { "xQueueCreate*", NULL, ADVICE_CREATE },
    { "xSemaphoreCreate*", NULL, ADVICE_CREATE },
    { "xTimerCreate*", NULL, ADVICE_CREATE },
    { "xTimerDelete", NULL, ADVICE_TASK },
    { "vQueueDelete", NULL, ADVICE_TASK },
    { "vSemaphoreDelete", NULL, ADVICE_TASK },
    { "vEventGroupDelete", NULL, ADVICE_TASK },
    { "xStreamBufferReset", NULL, "Use xStreamBufferResetFromISR() (FreeRTOS 11 or later)." },
    { "xMessageBufferReset", NULL, "Use xMessageBufferResetFromISR() (FreeRTOS 11 or later)." },
    { "osDelay", NULL, ADVICE_WAIT },
    { "osDelayUntil", NULL, ADVICE_WAIT },
    { "osThreadFlagsWait", NULL, ADVICE_WAIT },
    { "osTimerStart", NULL, ADVICE_TASK },
    { "osTimerStop", NULL, ADVICE_TASK },
    { "osThreadNew", NULL, ADVICE_CREATE },
    { "osThreadYield", NULL, "Remove it: the scheduler runs when the interrupt ends." },
    { "HAL_Delay", "hangs if the tick interrupt cannot preempt this one", ADVICE_LATER },
    { "delay", STALLS, ADVICE_LATER },
    { "sleep_ms", STALLS, ADVICE_LATER },
    { "sleep_us", STALLS, ADVICE_LATER },
    { "printf", PRINTS, ADVICE_PRINT },
    { "fprintf", PRINTS, ADVICE_PRINT },
    { "vprintf", PRINTS, ADVICE_PRINT },
    { "puts", PRINTS, ADVICE_PRINT },
    { "putchar", PRINTS, ADVICE_PRINT },
    { "malloc", USES_HEAP, ADVICE_BUFFER },
    { "calloc", USES_HEAP, ADVICE_BUFFER },
    { "realloc", USES_HEAP, ADVICE_BUFFER },
    { "pvPortMalloc", USES_HEAP, ADVICE_BUFFER },
    { "free", USES_HEAP, ADVICE_FREE },
    { "vPortFree", USES_HEAP, ADVICE_FREE },
    { "ESP_LOGE", PRINTS, "Use ESP_EARLY_LOGE(), or log from a task." },
    { "ESP_LOGW", PRINTS, "Use ESP_EARLY_LOGW(), or log from a task." },
    { "ESP_LOGI", PRINTS, "Use ESP_EARLY_LOGI(), or log from a task." },
    { "ESP_LOGD", PRINTS, "Use ESP_EARLY_LOGD(), or log from a task." },
    { "ESP_LOGV", PRINTS, "Use ESP_EARLY_LOGV(), or log from a task." },
};

/* CMSIS-RTOS2 allows these with a timeout of 0. */
static const struct { const char *name; size_t timeout; } _allowed_without_wait[] = {
    { "osSemaphoreAcquire", 1 },
    { "osMessageQueuePut", 3 },
    { "osMessageQueueGet", 3 },
    { "osEventFlagsWait", 3 },
};

/* =========================================================================
 * The walk through each function, as if it ran in an interrupt
 * ========================================================================= */

typedef struct {
    FileIndex *index;
    FileCalls *calls;           /* the summary that is filled in */
    HashMap *handles;           /* semaphore handle -> HandleKind */
} Scan;

typedef struct {
    Scan *scan;
    const EmbeddedFunction *function;
    FunctionCalls *calls;
    bool stopped;               /* the rest may not run in an interrupt */
    ConditionSet conditions;    /* they decide whether this part runs */
} Walk;

static bool _calls_name(const FileIndex *index, const EmbeddedFunction *function, const char *name)
{
    for (size_t i = 0; i < function->call_count; i++) {
        const char *called = index->calls[function->first_call + i].name;
        if (called && strcmp(called, name) == 0) return true;
    }
    return false;
}

/* Do all definitions of this function make the call? If not, the call exists
 * only in some builds, and which other definitions go with it is not known. */
static bool _twins_agree(const FileIndex *index, const EmbeddedFunction *function, const char *name)
{
    if (!function->has_twin) return true;
    int twins = 0;
    for (int i = find_function(index, function->name); i >= 0; i = index->functions[i].next_same)
        if (++twins > MAX_TWINS || !_calls_name(index, &index->functions[i], name)) return false;
    return true;
}

static void _note_call(Walk *w, const CallSite *site, const char *outside)
{
    bool uncertain = !_twins_agree(w->scan->index, w->function, site->name);
    if (!call_list_add(&w->calls->steps, (CallStep){ site->target, (char *)outside, uncertain,
                                                       w->conditions }))
        w->scan->index->failed = true;
}

/* =========================================================================
 * Semaphore handles that always hold a mutex
 * ========================================================================= */

typedef enum {
    HANDLE_MUTEX = 1,
    HANDLE_OTHER = 2
} HandleKind;

typedef struct {
    Scan *scan;
    const EmbeddedFunction *function;       /* NULL at file scope */
} HandleSearch;

/* Write lock, or dev.lock for both dev.lock and dev->lock. False for anything
 * else, and for names too long to keep. */
static bool _write_handle_name(char *name, size_t size, const CioptNode *node)
{
    node = without_casts(node);
    int written = -1;
    if (node && node->type == CIOPT_NODE_IDENTIFIER) {
        written = snprintf(name, size, "%s", node->data.identifier.name);
    } else if (node && node->type == CIOPT_NODE_MEMBER_ACCESS && node->data.member_access.member &&
               _write_handle_name(name, size, node->data.member_access.object)) {
        size_t used = strlen(name);
        name += used;
        size -= used;
        written = snprintf(name, size, ".%s", node->data.member_access.member);
    }
    return written >= 0 && (size_t)written < size;
}

static size_t _handle_kind(const Scan *scan, const char *name)
{
    return (size_t)hashmap_get(scan->handles, name);
}

static bool _holds_mutex(const Scan *scan, const EmbeddedFunction *function, const CioptNode *handle)
{
    char name[MAX_HANDLE_NAME];
    if (!_write_handle_name(name, sizeof(name), handle) ||
        _handle_kind(scan, name) != HANDLE_MUTEX) return false;
    const char *member = strrchr(name, '.');
    return member ? _handle_kind(scan, member) == HANDLE_MUTEX : !is_local(function, name);
}

static bool _creates_mutex(const FileIndex *index, const CioptNode *node)
{
    static const char *const creators[] = {
        "xSemaphoreCreateMutex", "xSemaphoreCreateMutexStatic",
        "xSemaphoreCreateRecursiveMutex", "xSemaphoreCreateRecursiveMutexStatic",
    };
    return node && node->type == CIOPT_NODE_CALL &&
           name_in(node->data.call.name, creators, COUNT_OF(creators)) &&
           !ciopt_find_macro(index->program, node->data.call.name);
}

static bool _is_null(const CioptNode *node)
{
    return node && ((node->type == CIOPT_NODE_INT_LITERAL && node->data.int_literal.value == 0) ||
                    (node->type == CIOPT_NODE_IDENTIFIER && node->data.identifier.name &&
                     strcmp(node->data.identifier.name, "NULL") == 0));
}

static void _add_kind(Scan *scan, const char *name, HandleKind kind)
{
    if (hashmap_put(scan->handles, name, (void *)(_handle_kind(scan, name) | kind)) != 0)
        scan->index->failed = true;
}

/* A member is noted twice: as dev.lock, and as .lock for every other object. */
static void _note_handle(const HandleSearch *search, const CioptNode *handle, const CioptNode *value)
{
    value = without_casts(value);
    while (value && value->type == CIOPT_NODE_ASSIGNMENT)
        value = without_casts(value->data.assignment.value);
    if (_is_null(value) || !handle) return;
    HandleKind kind = _creates_mutex(search->scan->index, value) ? HANDLE_MUTEX : HANDLE_OTHER;
    if (handle->type == CIOPT_NODE_VARIABLE_DECL) {
        _add_kind(search->scan, handle->data.var_decl.name, kind);
        return;
    }
    char name[MAX_HANDLE_NAME];
    if (handle->type == CIOPT_NODE_MEMBER_ACCESS && handle->data.member_access.member &&
        snprintf(name, sizeof(name), ".%s", handle->data.member_access.member) > 0)
        _add_kind(search->scan, name, kind);
    if (handle->type == CIOPT_NODE_IDENTIFIER && search->function &&
        is_local(search->function, handle->data.identifier.name)) return;
    if (_write_handle_name(name, sizeof(name), handle)) _add_kind(search->scan, name, kind);
}

static void _collect_handles(CioptNode *node, void *ctx)
{
    HandleSearch *search = (HandleSearch *)ctx;
    if (node->type == CIOPT_NODE_VARIABLE_DECL && !search->function && node->data.var_decl.init)
        _note_handle(search, node, node->data.var_decl.init);
    else if (node->type == CIOPT_NODE_ASSIGNMENT)
        _note_handle(search, node->data.assignment.target, node->data.assignment.value);
    else if (node->type == CIOPT_NODE_UNARY_OP && node->data.unary_op.op &&
             strcmp(node->data.unary_op.op, "&") == 0)
        /* Whoever gets the address may store something else */
        _note_handle(search, node->data.unary_op.operand, NULL);
    ciopt_node_visit_children(node, _collect_handles, search);
}

static void _find_mutexes(Scan *scan)
{
    const FileIndex *index = scan->index;
    const CioptNodeList *stmts = &index->program->data.block.stmts;
    HandleSearch search = { scan, NULL };
    for (size_t i = 0; i < stmts->count; i++)
        if (stmts->nodes[i]->type != CIOPT_NODE_FUNCTION_DEF) _collect_handles(stmts->nodes[i], &search);
    for (size_t i = 0; i < index->count; i++) {
        search.function = &index->functions[i];
        if (search.function->node->data.func_def.body)
            _collect_handles(search.function->node->data.func_def.body, &search);
    }
}

/* =========================================================================
 * Judging a call
 * ========================================================================= */

static void _report(Walk *w, const CallSite *site, const char *rule, PatternSeverity severity,
                    const char *description, const char *suggestion)
{
    InterruptIssue issue = {
        .rule = rule, .severity = severity, .lineno = site->node->lineno,
        .end_lineno = site->node->end_lineno, .description = (char *)description,
        .advice = suggestion, .call = (char *)site->name,
        .conditions = w->conditions };
    if (!function_calls_add_issue(w->calls, issue)) w->scan->index->failed = true;
}

static bool _uses_mutex(const Walk *w, const CallSite *site)
{
    static const char *const always[] = {
        "xSemaphoreTakeRecursive", "xSemaphoreGiveRecursive", "osMutexAcquire", "osMutexRelease",
    };
    static const char *const with_handle[] = {
        "xSemaphoreTake", "xSemaphoreGive", "xSemaphoreTakeFromISR", "xSemaphoreGiveFromISR",
    };
    if (name_in(site->api, always, COUNT_OF(always))) return true;
    /* In a macro the name may be a parameter */
    return site->call == site->node && site->call->data.call.args.count > 0 &&
           name_in(site->api, with_handle, COUNT_OF(with_handle)) &&
           _holds_mutex(w->scan, w->function, site->call->data.call.args.nodes[0]);
}

static void _report_unsafe(Walk *w, const CallSite *site, const char *name, const char *advice)
{
    char description[256];
    snprintf(description, sizeof(description), "%s() must not be called in an interrupt", name);
    _report(w, site, "isr_unsafe_call", PATTERN_CRITICAL, description, advice);
}

/* Returns false for a function that CiOpt knows nothing about. */
static bool _check_api(Walk *w, const CallSite *site)
{
    char description[256];
    if (_uses_mutex(w, site)) {
        snprintf(description, sizeof(description),
                 "%s() in an interrupt - only a task can own a mutex", site->api);
        _report(w, site, "isr_mutex", PATTERN_CRITICAL, description,
                "Use a binary semaphore, or let a task do the work that needs the mutex.");
        return true;
    }
    for (size_t i = 0; i < COUNT_OF(_calls); i++) {
        if (!matches_name(_calls[i].name, site->api)) continue;
        if (!_calls[i].slow) {
            _report_unsafe(w, site, site->api, _calls[i].advice);
            return true;
        }
        snprintf(description, sizeof(description), "%s() in an interrupt - %s",
                 site->api, _calls[i].slow);
        _report(w, site, "isr_slow_call", PATTERN_WARNING, description, _calls[i].advice);
        return true;
    }
    for (size_t i = 0; i < COUNT_OF(_allowed_without_wait); i++) {
        if (strcmp(site->api, _allowed_without_wait[i].name) != 0) continue;
        if (!waits(w->scan->index, w->function, site, _allowed_without_wait[i].timeout)) return true;
        snprintf(description, sizeof(description), "%s() must not wait in an interrupt", site->api);
        _report(w, site, "isr_unsafe_call", PATTERN_CRITICAL, description, "Use a timeout of 0.");
        return true;
    }
    return false;
}

static bool _is_return(const char *word, bool is_call)
{
    (void)is_call;
    return strcmp(word, "return") == 0;
}

static bool _is_if(const char *word, bool is_call)
{
    (void)is_call;
    return strcmp(word, "if") == 0;
}

static bool _is_do(const char *word, bool is_call)
{
    (void)is_call;
    return strcmp(word, "do") == 0;
}

/* #define TASK_ONLY() if (xPortInIsrContext()) return
 * #define IF_TASK if (!xPortInIsrContext()), which guards what follows it */
static bool _guards_the_rest(const FileIndex *index, const char *macro)
{
    return macro_has_word(index, macro, is_context_word) &&
           (macro_has_word(index, macro, _is_return) ||
            (macro_has_word(index, macro, _is_if) && !macro_has_word(index, macro, _is_do)));
}

static void _check_call(Walk *w, const CioptNode *node)
{
    const AnalysisConfig *config = w->scan->index->config;
    const char *const *unsafe = (const char *const *)config->isr_unsafe_calls;
    CallSite site = resolve_call(w->scan->index, w->function, node);
    if (site.target >= 0)
        _note_call(w, &site, NULL);
    else if (name_in(site.name, unsafe, config->isr_unsafe_calls_count))
        _report_unsafe(w, &site, site.name, ADVICE_TASK);
    else if (name_in(site.api, unsafe, config->isr_unsafe_calls_count))
        _report_unsafe(w, &site, site.api, ADVICE_TASK);
    else if (site.api && !_check_api(w, &site))
        _note_call(w, &site, site.api);
    if (site.is_macro && _guards_the_rest(w->scan->index, node->type == CIOPT_NODE_CALL
            ? node->data.call.name : node->data.identifier.name)) w->stopped = true;
}

/* =========================================================================
 * Which parts of a function run in an interrupt
 * ========================================================================= */

/* A function of another file may be the one that asks whether an interrupt is
 * running. That is known when all files have been read. */
typedef struct {
    const Walk *walk;
    ConditionSet set;
} ConditionSearch;

static void _note_condition(CioptNode *node, void *ctx)
{
    ConditionSearch *search = (ConditionSearch *)ctx;
    const Walk *w = search->walk;
    if (node->type == CIOPT_NODE_CALL) {
        CallSite site = resolve_call(w->scan->index, w->function, node);
        int at = site.api ? call_names_add(&w->calls->conditions, &w->calls->condition_count, site.api) : 0;
        if (at < 0) w->scan->index->failed = true;
        else if (site.api) search->set |= CONDITION_BIT(at);
    }
    ciopt_node_visit_children(node, _note_condition, ctx);
}

static ConditionSet _conditions_in(const Walk *w, CioptNode *condition)
{
    ConditionSearch search = { w, 0 };
    if (condition) _note_condition(condition, &search);
    return search.set;
}

typedef enum { RUNS_MAYBE, RUNS_ALWAYS, RUNS_NEVER, RUNS_UNPROVEN } Outcome;

/* Unproven: it asks whether an interrupt is running, uses a constant whose value
 * is not known here, or depends on what the caller of a helper passed in. */
static Outcome _outcome(const Walk *w, CioptNode *condition)
{
    if (!condition) return RUNS_MAYBE;
    if (tests_context(w->scan->index, w->function, condition)) return RUNS_UNPROVEN;
    if (!w->calls->is_handler && depends_on_parameter(w->function, condition))
        return RUNS_UNPROVEN;
    Value value = evaluate(w->function, condition);
    if (value.kind == VALUE_UNPROVEN) return RUNS_UNPROVEN;
    if (value.kind == VALUE_UNKNOWN) return RUNS_MAYBE;
    return value.number ? RUNS_ALWAYS : RUNS_NEVER;
}

static bool _leaves_function(CioptNode *node, void *ctx)
{
    (void)ctx;
    return node->type == CIOPT_NODE_RETURN || node->type == CIOPT_NODE_GOTO;
}

static bool _may_leave(CioptNode *node)
{
    return ciopt_any_node(node, _leaves_function, NULL) || ciopt_never_continues(node);
}

/* Code that may not run at all. If it can leave, the rest may not run either. */
static void _skip(Walk *w, CioptNode *node)
{
    if (_may_leave(node)) w->stopped = true;
}

static void _walk(CioptNode *node, void *ctx);

static void _walk_if_present(Walk *w, CioptNode *node)
{
    if (node) _walk(node, w);
}

/* Code that runs only under these conditions. If it can leave, so does the rest. */
static void _walk_guarded(Walk *w, ConditionSet conditions, CioptNode *node)
{
    ConditionSet before = w->conditions;
    w->conditions |= conditions;
    _walk_if_present(w, node);
    if (!_may_leave(node)) w->conditions = before;
}

static void _walk_choice(Walk *w, CioptNode *condition, CioptNode *yes, CioptNode *no)
{
    _walk_if_present(w, condition);
    Outcome outcome = _outcome(w, condition);
    if (outcome == RUNS_UNPROVEN) {
        _skip(w, yes);
        _skip(w, no);
        return;
    }
    ConditionSet conditions = _conditions_in(w, condition);
    if (outcome != RUNS_NEVER) _walk_guarded(w, conditions, yes);
    bool stopped = w->stopped;
    w->stopped = false;
    if (outcome != RUNS_ALWAYS) _walk_guarded(w, conditions, no);
    w->stopped = w->stopped || stopped;
}

static void _walk_block(Walk *w, const CioptNodeList *stmts)
{
    bool reachable = true;
    for (size_t i = 0; i < stmts->count && !w->stopped; i++) {
        if (!reachable && ciopt_has_entry_point(stmts->nodes[i])) reachable = true;
        if (!reachable) continue;
        _walk(stmts->nodes[i], w);
        if (ciopt_never_continues(stmts->nodes[i])) reachable = false;
    }
}

static void _walk(CioptNode *node, void *ctx)
{
    Walk *w = (Walk *)ctx;
    if (w->stopped) return;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return;
        case CIOPT_NODE_CALL:
        case CIOPT_NODE_IDENTIFIER:
            _check_call(w, node);
            break;
        case CIOPT_NODE_BLOCK:
            _walk_block(w, &node->data.block.stmts);
            return;
        case CIOPT_NODE_IF:
            _walk_choice(w, node->data.if_stmt.condition,
                         node->data.if_stmt.then_is_off ? NULL : node->data.if_stmt.then_body,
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
        case CIOPT_NODE_SWITCH:
            _walk_if_present(w, node->data.switch_stmt.value);
            if (_outcome(w, node->data.switch_stmt.value) == RUNS_UNPROVEN)
                _skip(w, node->data.switch_stmt.body);
            else
                _walk_guarded(w, _conditions_in(w, node->data.switch_stmt.value),
                              node->data.switch_stmt.body);
            return;
        case CIOPT_NODE_FOR:
            _walk_if_present(w, node->data.for_loop.init);
            _walk_choice(w, node->data.for_loop.condition, node->data.for_loop.body, NULL);
            _walk_if_present(w, node->data.for_loop.update);
            return;
        case CIOPT_NODE_WHILE:
            _walk_choice(w, node->data.loop.condition, node->data.loop.body, NULL);
            return;
        default:
            break;
    }
    ciopt_node_visit_children(node, _walk, w);
}

/* =========================================================================
 * The summary of a file
 * ========================================================================= */

static void _mark_handler(int function, void *ctx)
{
    ((FileCalls *)ctx)->functions[function].is_handler = true;
}

static void _add_outside_handler(const char *name, void *ctx)
{
    Scan *scan = (Scan *)ctx;
    if (call_names_add(&scan->calls->handlers, &scan->calls->handler_count, name) < 0)
        scan->index->failed = true;
}

static bool _is_header(const char *path)
{
    size_t length = strlen(path);
    return length > 2 && path[length - 2] == '.' && (path[length - 1] == 'h' || path[length - 1] == 'H');
}

static void _note_callees(Scan *scan, const EmbeddedFunction *from, FunctionCalls *to)
{
    for (size_t c = 0; c < from->call_count; c++) {
        const CallSite *site = &scan->index->calls[from->first_call + c];
        if (site->target < 0 && !site->api) continue;
        CallStep step = { .target = site->target, .name = site->target < 0 ? (char *)site->api : NULL };
        if (!call_list_add(&to->callees, step)) scan->index->failed = true;
    }
}

static void _describe_functions(Scan *scan)
{
    const FileIndex *index = scan->index;
    bool is_header = _is_header(scan->calls->path);
    for (size_t i = 0; i < index->count; i++) {
        const EmbeddedFunction *from = &index->functions[i];
        FunctionCalls *to = &scan->calls->functions[i];
        to->name = strdup(from->name);
        if (!to->name) scan->index->failed = true;
        to->patterns = index->patterns[i];
        to->next_same = from->next_same;
        to->has_twin = from->has_twin;
        to->tests_context = from->tests_context;
        to->asks_context = tests_context(index, from, from->node->data.func_def.body);
        _note_callees(scan, from, to);
        to->is_visible = *from->name && (is_header || !from->node->data.func_def.is_static);
    }
}

/* A macro in capitals is not mistaken for a function. That leaves out the
 * thousands of register names in vendor headers. */
static void _note_macros(Scan *scan)
{
    const CioptNode *program = scan->index->program;
    for (size_t i = 0; i < program->data.program.macros_count; i++) {
        const char *name = program->data.program.macros[i].name;
        const char *p = name;
        while (*p && !islower((unsigned char)*p)) p++;
        if (*p && hashmap_put(scan->calls->macros, name, scan) != 0) scan->index->failed = true;
    }
}

void summarize_interrupt_calls(FileIndex *index, FileCalls *calls)
{
    Scan scan = { index, calls, hashmap_create(0) };
    if (!scan.handles) { index->failed = true; return; }
    _describe_functions(&scan);
    _note_macros(&scan);
    find_handlers(index, _mark_handler, calls);
    find_outside_handlers(index, _add_outside_handler, &scan);
    _find_mutexes(&scan);
    for (size_t i = 0; i < index->count && !index->failed; i++) {
        Walk walk = { &scan, &index->functions[i], &calls->functions[i], false, 0 };
        _walk_if_present(&walk, walk.function->node->data.func_def.body);
    }
    hashmap_free(scan.handles, NULL);
}
