#include "embedded_index.h"
#include "control_flow.h"
#include "../utils/string_builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TWINS 8
#define MAX_PATH_NAMES 10

/* =========================================================================
 * Calls that do not belong in an interrupt
 * ========================================================================= */

typedef struct {
    const char *name;
    const char *replacement;
} Counterpart;

static const Counterpart _counterparts[] = {
    { "xQueueSend", "xQueueSendFromISR" },
    { "xQueueSendToBack", "xQueueSendToBackFromISR" },
    { "xQueueSendToFront", "xQueueSendToFrontFromISR" },
    { "xQueueOverwrite", "xQueueOverwriteFromISR" },
    { "xQueueReceive", "xQueueReceiveFromISR" },
    { "xQueuePeek", "xQueuePeekFromISR" },
    { "xQueueSelectFromSet", "xQueueSelectFromSetFromISR" },
    { "uxQueueMessagesWaiting", "uxQueueMessagesWaitingFromISR" },
    { "xSemaphoreGive", "xSemaphoreGiveFromISR" },
    { "xSemaphoreTake", "xSemaphoreTakeFromISR" },
    { "uxSemaphoreGetCount", "uxSemaphoreGetCountFromISR" },
    { "xTaskNotify", "xTaskNotifyFromISR" },
    { "xTaskNotifyIndexed", "xTaskNotifyIndexedFromISR" },
    { "xTaskNotifyGive", "vTaskNotifyGiveFromISR" },
    { "xTaskNotifyGiveIndexed", "vTaskNotifyGiveIndexedFromISR" },
    { "xTaskNotifyAndQuery", "xTaskNotifyAndQueryFromISR" },
    { "xTaskNotifyAndQueryIndexed", "xTaskNotifyAndQueryIndexedFromISR" },
    { "xEventGroupSetBits", "xEventGroupSetBitsFromISR" },
    { "xEventGroupClearBits", "xEventGroupClearBitsFromISR" },
    { "xEventGroupGetBits", "xEventGroupGetBitsFromISR" },
    { "xTimerStart", "xTimerStartFromISR" },
    { "xTimerStop", "xTimerStopFromISR" },
    { "xTimerReset", "xTimerResetFromISR" },
    { "xTimerChangePeriod", "xTimerChangePeriodFromISR" },
    { "xTimerPendFunctionCall", "xTimerPendFunctionCallFromISR" },
    { "xStreamBufferSend", "xStreamBufferSendFromISR" },
    { "xStreamBufferReceive", "xStreamBufferReceiveFromISR" },
    { "xMessageBufferSend", "xMessageBufferSendFromISR" },
    { "xMessageBufferReceive", "xMessageBufferReceiveFromISR" },
    { "vTaskResume", "xTaskResumeFromISR" },
};

#define ADVICE_WAIT "Wake a task from the interrupt and wait there instead."
#define ADVICE_TASK "Wake a task from the interrupt and make this call there."
#define ADVICE_CREATE "Create it in a task, or before the scheduler starts."

typedef struct {
    const char *name;
    bool is_prefix;
    const char *advice;
} ForbiddenCall;

static const ForbiddenCall _forbidden[] = {
    { "vTaskDelay", false, ADVICE_WAIT },
    { "vTaskDelayUntil", false, ADVICE_WAIT },
    { "xTaskDelayUntil", false, ADVICE_WAIT },
    { "xTaskAbortDelay", false, ADVICE_TASK },
    { "ulTaskNotifyTake", false, ADVICE_WAIT },
    { "ulTaskNotifyTakeIndexed", false, ADVICE_WAIT },
    { "xTaskNotifyWait", false, ADVICE_WAIT },
    { "xTaskNotifyWaitIndexed", false, ADVICE_WAIT },
    { "xEventGroupWaitBits", false, ADVICE_WAIT },
    { "xEventGroupSync", false, ADVICE_WAIT },
    { "vTaskSuspend", false, ADVICE_TASK },
    { "vTaskSuspendAll", false, "Use taskENTER_CRITICAL_FROM_ISR() to protect shared data." },
    { "xTaskResumeAll", false, "Use taskEXIT_CRITICAL_FROM_ISR() to end a critical section." },
    { "vTaskDelete", false, ADVICE_TASK },
    { "xQueueReset", false, ADVICE_TASK },
    { "vTaskPrioritySet", false, ADVICE_TASK },
    { "xTaskCreate", true, ADVICE_CREATE },
    { "xQueueCreate", true, ADVICE_CREATE },
    { "xSemaphoreCreate", true, ADVICE_CREATE },
    { "xTimerCreate", true, ADVICE_CREATE },
    { "xTimerDelete", false, ADVICE_TASK },
    { "vQueueDelete", false, ADVICE_TASK },
    { "vSemaphoreDelete", false, ADVICE_TASK },
    { "vEventGroupDelete", false, ADVICE_TASK },
    { "xStreamBufferReset", false, "Use xStreamBufferResetFromISR() (FreeRTOS 11 or later)." },
    { "xMessageBufferReset", false, "Use xMessageBufferResetFromISR() (FreeRTOS 11 or later)." },
    { "osDelay", false, ADVICE_WAIT },
    { "osDelayUntil", false, ADVICE_WAIT },
    { "osThreadFlagsWait", false, ADVICE_WAIT },
    { "osTimerStart", false, ADVICE_TASK },
    { "osTimerStop", false, ADVICE_TASK },
    { "osThreadNew", false, ADVICE_CREATE },
    { "osThreadYield", false, "Remove it: the scheduler runs when the interrupt ends." },
};

/* CMSIS-RTOS2 allows these with a timeout of 0. */
static const struct { const char *name; size_t timeout; } _allowed_without_wait[] = {
    { "osSemaphoreAcquire", 1 },
    { "osMessageQueuePut", 3 },
    { "osMessageQueueGet", 3 },
    { "osEventFlagsWait", 3 },
};

static const struct { const char *name; const char *problem; const char *advice; } _slow[] = {
    { "HAL_Delay", "hangs if the tick interrupt cannot preempt this one",
      "Set a flag or start a timer, and wait outside the interrupt." },
    { "delay", "keeps everything else waiting",
      "Set a flag or start a timer, and wait outside the interrupt." },
    { "sleep_ms", "keeps everything else waiting",
      "Set a flag or start a timer, and wait outside the interrupt." },
    { "sleep_us", "keeps everything else waiting",
      "Set a flag or start a timer, and wait outside the interrupt." },
    { "printf", "slow, and may wait for a lock", "Print outside the interrupt." },
    { "fprintf", "slow, and may wait for a lock", "Print outside the interrupt." },
    { "vprintf", "slow, and may wait for a lock", "Print outside the interrupt." },
    { "puts", "slow, and may wait for a lock", "Print outside the interrupt." },
    { "putchar", "slow, and may wait for a lock", "Print outside the interrupt." },
    { "malloc", "slow, and the heap may be in use", "Use a buffer allocated beforehand." },
    { "calloc", "slow, and the heap may be in use", "Use a buffer allocated beforehand." },
    { "realloc", "slow, and the heap may be in use", "Use a buffer allocated beforehand." },
    { "pvPortMalloc", "slow, and the heap may be in use", "Use a buffer allocated beforehand." },
    { "free", "slow, and the heap may be in use", "Free the memory outside the interrupt." },
    { "vPortFree", "slow, and the heap may be in use", "Free the memory outside the interrupt." },
    { "ESP_LOGE", "slow, and may wait for a lock", "Use ESP_EARLY_LOGE(), or log from a task." },
    { "ESP_LOGW", "slow, and may wait for a lock", "Use ESP_EARLY_LOGW(), or log from a task." },
    { "ESP_LOGI", "slow, and may wait for a lock", "Use ESP_EARLY_LOGI(), or log from a task." },
    { "ESP_LOGD", "slow, and may wait for a lock", "Use ESP_EARLY_LOGD(), or log from a task." },
    { "ESP_LOGV", "slow, and may wait for a lock", "Use ESP_EARLY_LOGV(), or log from a task." },
};

/* =========================================================================
 * The walk from the handlers through the functions they call
 * ========================================================================= */

typedef struct {
    bool seen;
    bool uncertain;             /* came through one of several definitions */
    int caller;                 /* the function that led here, or -1 for a handler */
    int handler;                /* the function the path starts with */
    int depth;
} Visit;

typedef struct {
    FileIndex *index;
    HashMap *handles;           /* semaphore handle -> HandleKind */
    Visit *visits;              /* per function */
    int *queue;                 /* functions in the order they were reached */
    size_t count;
} Scan;

typedef struct {
    Scan *scan;
    int id;
    const EmbeddedFunction *function;
    size_t next_call;
    bool stopped;               /* the rest may not run in an interrupt */
} Walk;

/* The first visit has the shortest path, because the queue is in that order. */
static void _add_visit(Scan *scan, int function, Visit visit)
{
    if (scan->visits[function].seen) return;
    visit.seen = true;
    scan->visits[function] = visit;
    scan->queue[scan->count++] = function;
}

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

static void _follow_call(Walk *w, const CallSite *site)
{
    const FileIndex *index = w->scan->index;
    Visit visit = w->scan->visits[w->id];
    visit.caller = w->id;
    visit.depth++;
    visit.uncertain = visit.uncertain || !_twins_agree(index, w->function, site->name);
    for (int i = site->target; i >= 0; i = index->functions[i].next_same)
        if (!visit.uncertain || !index->functions[i].has_twin) _add_visit(w->scan, i, visit);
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

/* lock, or dev.lock for both dev.lock and dev->lock. False for anything else. */
static bool _write_handle_name(StringBuilder *name, const CioptNode *node)
{
    node = without_casts(node);
    if (node && node->type == CIOPT_NODE_IDENTIFIER)
        return sb_append(name, node->data.identifier.name) == 0;
    return node && node->type == CIOPT_NODE_MEMBER_ACCESS && node->data.member_access.member &&
           _write_handle_name(name, node->data.member_access.object) &&
           sb_appendf(name, ".%s", node->data.member_access.member) == 0;
}

static size_t _handle_kind(const Scan *scan, const char *name)
{
    return (size_t)hashmap_get(scan->handles, name);
}

static bool _holds_mutex(const Scan *scan, const EmbeddedFunction *function, const CioptNode *handle)
{
    StringBuilder *name = sb_create();
    if (!name) { scan->index->failed = true; return false; }
    bool found = false;
    if (_write_handle_name(name, handle)) {
        const char *text = sb_to_string(name);
        const char *member = strrchr(text, '.');
        found = _handle_kind(scan, text) == HANDLE_MUTEX &&
                (member ? _handle_kind(scan, member) == HANDLE_MUTEX : !is_local(function, text));
    }
    sb_free(name, NULL);
    return found;
}

static bool _creates_mutex(const CioptNode *node)
{
    static const char *const creators[] = {
        "xSemaphoreCreateMutex", "xSemaphoreCreateMutexStatic",
        "xSemaphoreCreateRecursiveMutex", "xSemaphoreCreateRecursiveMutexStatic",
    };
    return node && node->type == CIOPT_NODE_CALL &&
           name_in(node->data.call.name, creators, COUNT_OF(creators));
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
    HandleKind kind = _creates_mutex(value) ? HANDLE_MUTEX : HANDLE_OTHER;
    if (handle->type == CIOPT_NODE_VARIABLE_DECL) {
        _add_kind(search->scan, handle->data.var_decl.name, kind);
        return;
    }
    StringBuilder *name = sb_create();
    if (!name) { search->scan->index->failed = true; return; }
    if (handle->type == CIOPT_NODE_MEMBER_ACCESS && handle->data.member_access.member) {
        sb_appendf(name, ".%s", handle->data.member_access.member);
        _add_kind(search->scan, sb_to_string(name), kind);
        sb_clear(name);
    }
    bool is_own = handle->type == CIOPT_NODE_IDENTIFIER && search->function &&
                  is_local(search->function, handle->data.identifier.name);
    if (!is_own && _write_handle_name(name, handle))
        _add_kind(search->scan, sb_to_string(name), kind);
    sb_free(name, NULL);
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

static void _find_mutexes(Scan *scan, CioptNode *program)
{
    const FileIndex *index = scan->index;
    bool any = false;
    for (size_t i = 0; !any && i < index->call_count; i++) any = _creates_mutex(index->calls[i].node);
    for (size_t i = 0; any && i < program->data.block.stmts.count; i++) {
        CioptNode *node = program->data.block.stmts.nodes[i];
        HandleSearch search = { scan, NULL };
        if (node->type != CIOPT_NODE_FUNCTION_DEF) _collect_handles(node, &search);
    }
    for (size_t i = 0; any && i < index->count; i++) {
        HandleSearch search = { scan, &index->functions[i] };
        CioptNode *body = index->functions[i].node->data.func_def.body;
        if (body) _collect_handles(body, &search);
    }
}

/* =========================================================================
 * Reporting a call
 * ========================================================================= */

/* "handler -> helper -> call". Long paths keep only the handler and the end. */
static StringBuilder *_call_path(const Scan *scan, int function, const char *call)
{
    StringBuilder *path = sb_create();
    const char *names[MAX_PATH_NAMES];
    size_t count = 0, limit = MAX_PATH_NAMES;
    const EmbeddedFunction *functions = scan->index->functions;
    if (!path) return NULL;
    if (scan->visits[function].depth >= MAX_PATH_NAMES) {
        sb_appendf(path, "%s -> ... -> ", functions[scan->visits[function].handler].name);
        limit--;
    }
    for (int i = function; i >= 0 && count < limit; i = scan->visits[i].caller)
        names[count++] = functions[i].name;
    while (count > 0) sb_appendf(path, "%s -> ", names[--count]);
    if (sb_append(path, call) == 0) return path;
    sb_free(path, NULL);
    return NULL;
}

static void _report(Walk *w, const CallSite *site, const char *rule, PatternSeverity severity,
                    const char *description, const char *suggestion)
{
    StringBuilder *path = _call_path(w->scan, w->id, site->name);
    if (!path) { w->scan->index->failed = true; return; }
    report_finding(w->scan->index, (size_t)w->id, rule, severity,
                   site->node->lineno, site->node->end_lineno, description, suggestion,
                   sb_to_string(path));
    sb_free(path, NULL);
}

static bool _uses_mutex(const Walk *w, const CallSite *site)
{
    static const char *const always[] = {
        "xSemaphoreTakeRecursive", "xSemaphoreGiveRecursive", "osMutexAcquire", "osMutexRelease",
    };
    static const char *const with_handle[] = {
        "xSemaphoreTake", "xSemaphoreGive", "xSemaphoreTakeFromISR", "xSemaphoreGiveFromISR",
    };
    if (name_in(site->name, always, COUNT_OF(always))) return true;
    if (!name_in(site->name, with_handle, COUNT_OF(with_handle)) ||
        site->node->data.call.args.count == 0) return false;
    return _holds_mutex(w->scan, w->function, site->node->data.call.args.nodes[0]);
}

static bool _is_forbidden(const ForbiddenCall *call, const char *name)
{
    return call->is_prefix ? strncmp(name, call->name, strlen(call->name)) == 0
                           : strcmp(name, call->name) == 0;
}

static bool _waits(const Walk *w, const CallSite *site)
{
    for (size_t i = 0; i < COUNT_OF(_allowed_without_wait); i++)
        if (strcmp(site->name, _allowed_without_wait[i].name) == 0)
            return is_nonzero_argument(w->function, site->node, _allowed_without_wait[i].timeout);
    return false;
}

static bool _check_unsafe(Walk *w, const CallSite *site)
{
    char description[256], suggestion[128];
    const char *advice = NULL;
    snprintf(description, sizeof(description), "%s() must not be called in an interrupt", site->name);
    for (size_t i = 0; !advice && i < COUNT_OF(_counterparts); i++) {
        if (strcmp(site->name, _counterparts[i].name) != 0) continue;
        snprintf(suggestion, sizeof(suggestion), "Use %s() instead.", _counterparts[i].replacement);
        advice = suggestion;
    }
    for (size_t i = 0; !advice && i < COUNT_OF(_forbidden); i++)
        if (_is_forbidden(&_forbidden[i], site->name)) advice = _forbidden[i].advice;
    if (!advice && _waits(w, site)) {
        snprintf(description, sizeof(description),
                 "%s() must not wait in an interrupt", site->name);
        advice = "Use a timeout of 0.";
    }
    const AnalysisConfig *config = w->scan->index->config;
    if (!advice && name_in(site->name, (const char *const *)config->isr_unsafe_calls,
                           config->isr_unsafe_calls_count))
        advice = ADVICE_TASK;
    if (!advice) return false;
    _report(w, site, "isr_unsafe_call", PATTERN_CRITICAL, description, advice);
    return true;
}

static void _check_slow(Walk *w, const CallSite *site)
{
    for (size_t i = 0; i < COUNT_OF(_slow); i++) {
        if (strcmp(site->name, _slow[i].name) != 0) continue;
        char description[256];
        snprintf(description, sizeof(description), "%s() in an interrupt - %s",
                 site->name, _slow[i].problem);
        _report(w, site, "isr_slow_call", PATTERN_WARNING, description, _slow[i].advice);
        return;
    }
}

static void _check_call(Walk *w, const CallSite *site)
{
    if (!site->name) return;
    if (site->target >= 0) {
        _follow_call(w, site);
    } else if (_uses_mutex(w, site)) {
        char description[256];
        snprintf(description, sizeof(description),
                 "%s() in an interrupt - only a task can own a mutex", site->name);
        _report(w, site, "isr_mutex", PATTERN_CRITICAL, description,
                "Use a binary semaphore, or let a task do the work that needs the mutex.");
    } else if (!_check_unsafe(w, site)) {
        _check_slow(w, site);
    }
}

/* =========================================================================
 * Which parts of a function run in an interrupt
 * ========================================================================= */

typedef enum { RUNS_MAYBE, RUNS_ALWAYS, RUNS_NEVER, RUNS_UNPROVEN } Outcome;

/* Unproven: it asks whether an interrupt is running, uses a constant whose value
 * is not known here, or depends on what the caller of a helper passed in. */
static Outcome _outcome(const Walk *w, CioptNode *condition)
{
    if (!condition) return RUNS_MAYBE;
    if (tests_context(w->scan->index, w->function, condition)) return RUNS_UNPROVEN;
    if (w->scan->visits[w->id].depth > 0 && depends_on_parameter(w->function, condition))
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

/* Code that may not run at all. If it can leave, the rest may not run either. */
static void _skip(Walk *w, CioptNode *node)
{
    if (ciopt_any_node(node, _leaves_function, NULL) || ciopt_never_continues(node))
        w->stopped = true;
}

static void _walk(CioptNode *node, void *ctx);

static void _walk_if_present(Walk *w, CioptNode *node)
{
    if (node) _walk(node, w);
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
    if (outcome != RUNS_NEVER) _walk_if_present(w, yes);
    bool stopped = w->stopped;
    w->stopped = false;
    if (outcome != RUNS_ALWAYS) _walk_if_present(w, no);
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

static void _walk_logical(Walk *w, const CioptNode *node)
{
    bool is_and = strcmp(node->data.binary_op.op, "&&") == 0;
    _walk_if_present(w, node->data.binary_op.left);
    Outcome left = _outcome(w, node->data.binary_op.left);
    if (left == RUNS_MAYBE || left == (is_and ? RUNS_ALWAYS : RUNS_NEVER))
        _walk_if_present(w, node->data.binary_op.right);
}

static void _walk_call(Walk *w, CioptNode *node)
{
    /* Both walks go in the same order, so the call is always further on */
    const CallSite *calls = w->scan->index->calls + w->function->first_call;
    while (w->next_call < w->function->call_count && calls[w->next_call].node != node) w->next_call++;
    if (w->next_call < w->function->call_count) _check_call(w, &calls[w->next_call++]);
}

static void _walk(CioptNode *node, void *ctx)
{
    Walk *w = (Walk *)ctx;
    if (w->stopped) return;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return;
        case CIOPT_NODE_CALL:
            _walk_call(w, node);
            break;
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
            if (!op || (strcmp(op, "&&") != 0 && strcmp(op, "||") != 0)) break;
            _walk_logical(w, node);
            return;
        }
        case CIOPT_NODE_SWITCH:
            _walk_if_present(w, node->data.switch_stmt.value);
            if (_outcome(w, node->data.switch_stmt.value) == RUNS_MAYBE)
                _walk_if_present(w, node->data.switch_stmt.body);
            else
                _skip(w, node->data.switch_stmt.body);
            return;
        case CIOPT_NODE_FOR:
        case CIOPT_NODE_WHILE: {
            Outcome outcome = _outcome(w, ciopt_loop_condition(node));
            if (outcome != RUNS_NEVER && outcome != RUNS_UNPROVEN) break;
            _walk_if_present(w, ciopt_loop_condition(node));
            if (outcome == RUNS_UNPROVEN) _skip(w, ciopt_loop_body(node));
            return;
        }
        default:
            break;
    }
    ciopt_node_visit_children(node, _walk, w);
}

static void _walk_function(Scan *scan, int id)
{
    const EmbeddedFunction *function = &scan->index->functions[id];
    Walk walk = { scan, id, function, 0, false };
    _walk_if_present(&walk, function->node->data.func_def.body);
}

/* =========================================================================
 * Interrupt handlers
 * ========================================================================= */

static bool _ends_with(const char *name, const char *end)
{
    size_t length = strlen(name), end_length = strlen(end);
    return length >= end_length && strcmp(name + length - end_length, end) == 0;
}

static bool _is_handler_name(const char *name)
{
    static const char *const system[] = { "SysTick_Handler", "PendSV_Handler", "SVC_Handler" };
    static const char *const from_task[] = {
        "HAL_ETH_RxAllocateCallback", "HAL_ETH_RxLinkCallback",
        "HAL_ETH_TxFreeCallback", "HAL_ETH_TxPtpCallback",
    };
    if (_ends_with(name, "_IRQHandler") || name_in(name, system, COUNT_OF(system))) return true;
    /* HAL_UART_RegisterCallback() and its relatives only store a callback */
    return strncmp(name, "HAL_", 4) == 0 && _ends_with(name, "Callback") &&
           !name_in(name, from_task, COUNT_OF(from_task)) &&
           strncmp(name, "HAL_UART_Abort", 14) != 0 && !strstr(name, "Register");
}

static void _add_handler(Scan *scan, int function)
{
    Visit visit = { .caller = -1, .handler = function };
    _add_visit(scan, function, visit);
}

static void _find_named_handlers(Scan *scan)
{
    const FileIndex *index = scan->index;
    for (size_t i = 0; i < index->count; i++) {
        const EmbeddedFunction *function = &index->functions[i];
        if (function->node->data.func_def.is_isr || _is_handler_name(function->name) ||
            name_in(function->name, (const char *const *)index->config->isr_handlers,
                    index->config->isr_handlers_count))
            _add_handler(scan, (int)i);
    }
}

static void _find_registered_handlers(Scan *scan)
{
    static const struct { const char *name; size_t argument; } registrations[] = {
        { "gpio_isr_handler_add", 1 }, { "gpio_isr_register", 0 }, { "esp_intr_alloc", 2 },
        { "esp_intr_alloc_intrstatus", 4 }, { "attachInterrupt", 1 },
        { "irq_set_exclusive_handler", 1 }, { "irq_add_shared_handler", 1 },
    };
    const FileIndex *index = scan->index;
    for (size_t f = 0; f < index->count; f++) {
        const EmbeddedFunction *function = &index->functions[f];
        for (size_t c = 0; c < function->call_count; c++) {
            const CallSite *site = &index->calls[function->first_call + c];
            if (!site->name || site->target >= 0) continue;
            const CioptNodeList *args = &site->node->data.call.args;
            for (size_t r = 0; r < COUNT_OF(registrations); r++) {
                if (args->count <= registrations[r].argument ||
                    strcmp(site->name, registrations[r].name) != 0) continue;
                int handler = referenced_function(index, function,
                                                  args->nodes[registrations[r].argument]);
                for (; handler >= 0; handler = index->functions[handler].next_same)
                    _add_handler(scan, handler);
            }
        }
    }
}

void check_interrupt_calls(FileIndex *index, CioptNode *program)
{
    Scan scan = { 0 };
    scan.index = index;
    scan.handles = hashmap_create(0);
    scan.visits = (Visit *)calloc(index->count, sizeof(Visit));
    scan.queue = (int *)malloc(index->count * sizeof(int));
    if (scan.handles && scan.visits && scan.queue) {
        _find_named_handlers(&scan);
        _find_registered_handlers(&scan);
        if (scan.count > 0) _find_mutexes(&scan, program);
        for (size_t i = 0; i < scan.count && !index->failed; i++) _walk_function(&scan, scan.queue[i]);
    } else {
        index->failed = true;
    }
    hashmap_free(scan.handles, NULL);
    free(scan.visits);
    free(scan.queue);
}
