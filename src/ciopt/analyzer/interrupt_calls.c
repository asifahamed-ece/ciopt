#include "embedded_index.h"
#include "control_flow.h"
#include "../utils/string_builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TWINS 8
#define MAX_PATH_NAMES 10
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
 * Reporting a call
 * ========================================================================= */

/* "handler -> helper -> call". Long paths keep only the handler and the end. */
static StringBuilder *_call_path(const Scan *scan, int function, const char *call)
{
    StringBuilder *path = sb_create();
    const char *names[MAX_PATH_NAMES];
    size_t count = 0, limit = MAX_PATH_NAMES;
    const EmbeddedFunction *functions = scan->index->functions;
    bool ok = path != NULL;
    if (!ok) return NULL;
    if (scan->visits[function].depth >= MAX_PATH_NAMES) {
        ok = sb_appendf(path, "%s -> ... -> ", functions[scan->visits[function].handler].name) == 0;
        limit--;
    }
    for (int i = function; i >= 0 && count < limit; i = scan->visits[i].caller)
        names[count++] = functions[i].name;
    while (ok && count > 0) ok = sb_appendf(path, "%s -> ", names[--count]) == 0;
    if (ok && sb_append(path, call) == 0) return path;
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

static void _check_api(Walk *w, const CallSite *site)
{
    char description[256];
    if (_uses_mutex(w, site)) {
        snprintf(description, sizeof(description),
                 "%s() in an interrupt - only a task can own a mutex", site->api);
        _report(w, site, "isr_mutex", PATTERN_CRITICAL, description,
                "Use a binary semaphore, or let a task do the work that needs the mutex.");
        return;
    }
    for (size_t i = 0; i < COUNT_OF(_calls); i++) {
        if (!matches_name(_calls[i].name, site->api)) continue;
        if (!_calls[i].slow) {
            _report_unsafe(w, site, site->api, _calls[i].advice);
            return;
        }
        snprintf(description, sizeof(description), "%s() in an interrupt - %s",
                 site->api, _calls[i].slow);
        _report(w, site, "isr_slow_call", PATTERN_WARNING, description, _calls[i].advice);
        return;
    }
    for (size_t i = 0; i < COUNT_OF(_allowed_without_wait); i++) {
        if (strcmp(site->api, _allowed_without_wait[i].name) != 0 ||
            !waits(w->scan->index, w->function, site, _allowed_without_wait[i].timeout)) continue;
        snprintf(description, sizeof(description), "%s() must not wait in an interrupt", site->api);
        _report(w, site, "isr_unsafe_call", PATTERN_CRITICAL, description, "Use a timeout of 0.");
    }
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
        _follow_call(w, &site);
    else if (name_in(site.name, unsafe, config->isr_unsafe_calls_count))
        _report_unsafe(w, &site, site.name, ADVICE_TASK);
    else if (name_in(site.api, unsafe, config->isr_unsafe_calls_count))
        _report_unsafe(w, &site, site.api, ADVICE_TASK);
    else if (site.api)
        _check_api(w, &site);
    if (site.is_macro && _guards_the_rest(w->scan->index, node->type == CIOPT_NODE_CALL
            ? node->data.call.name : node->data.identifier.name)) w->stopped = true;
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
                _walk_if_present(w, node->data.switch_stmt.body);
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

static void _add_handler(int function, void *ctx)
{
    Scan *scan = (Scan *)ctx;
    Visit visit = { .caller = -1, .handler = function };
    _add_visit(scan, function, visit);
}

static void _find_handlers(Scan *scan)
{
    static const FunctionTaker registrations[] = {
        { "gpio_isr_handler_add", 1 }, { "gpio_isr_register", 0 }, { "esp_intr_alloc", 2 },
        { "esp_intr_alloc_intrstatus", 4 }, { "attachInterrupt", 1 },
        { "irq_set_exclusive_handler", 1 }, { "irq_add_shared_handler", 1 },
    };
    const FileIndex *index = scan->index;
    for (size_t i = 0; i < index->count; i++) {
        const EmbeddedFunction *function = &index->functions[i];
        if (function->node->data.func_def.is_isr || _is_handler_name(function->name) ||
            name_in(function->name, (const char *const *)index->config->isr_handlers,
                    index->config->isr_handlers_count))
            _add_handler((int)i, scan);
    }
    find_passed_functions(index, registrations, COUNT_OF(registrations), _add_handler, scan);
}

void check_interrupt_calls(FileIndex *index)
{
    Scan scan = { 0 };
    scan.index = index;
    scan.handles = hashmap_create(0);
    scan.visits = (Visit *)calloc(index->count, sizeof(Visit));
    scan.queue = (int *)malloc(index->count * sizeof(int));
    if (scan.handles && scan.visits && scan.queue) {
        _find_handlers(&scan);
        if (scan.count > 0) _find_mutexes(&scan);
        for (size_t i = 0; i < scan.count && !index->failed; i++) {
            int id = scan.queue[i];
            Walk walk = { &scan, id, &index->functions[id], false };
            _walk_if_present(&walk, walk.function->node->data.func_def.body);
        }
    } else {
        index->failed = true;
    }
    hashmap_free(scan.handles, NULL);
    free(scan.visits);
    free(scan.queue);
}
