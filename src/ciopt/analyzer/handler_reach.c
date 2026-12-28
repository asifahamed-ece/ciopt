#include "handler_reach.h"
#include "control_flow.h"
#include <stdlib.h>
#include <string.h>

#define MAX_PASSES 100

typedef struct {
    const FileIndex *index;
    Reach *reach;
    bool *is_value;             /* per function: its name is used other than in a call */
    int *queue;
    size_t count;
} Search;

/* =========================================================================
 * Handlers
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

/* Calls that register a handler */
static const FunctionTaker _registrations[] = {
    { "gpio_isr_handler_add", 1 }, { "gpio_isr_register", 0 }, { "esp_intr_alloc", 2 },
    { "esp_intr_alloc_intrstatus", 4 }, { "attachInterrupt", 1 },
    { "irq_set_exclusive_handler", 1 }, { "irq_add_shared_handler", 1 },
};

void find_handlers(const FileIndex *index, void (*found)(int function, void *ctx), void *ctx)
{
    const AnalysisConfig *config = index->config;
    for (size_t i = 0; i < index->count; i++) {
        const EmbeddedFunction *function = &index->functions[i];
        if (function->node->data.func_def.is_isr || _is_handler_name(function->name) ||
            name_in(function->name, (const char *const *)config->isr_handlers,
                    config->isr_handlers_count))
            found((int)i, ctx);
    }
    find_passed_functions(index, _registrations, COUNT_OF(_registrations), found, ctx);
}

typedef struct {
    const FileIndex *index;
    void (*found)(const char *name, void *ctx);
    void *ctx;
} Outside;

static void _found_outside(const char *name, void *ctx)
{
    const Outside *outside = (const Outside *)ctx;
    if (find_function(outside->index, name) < 0) outside->found(name, outside->ctx);
}

void find_outside_handlers(const FileIndex *index, void (*found)(const char *name, void *ctx), void *ctx)
{
    Outside outside = { index, found, ctx };
    find_passed_names(index, _registrations, COUNT_OF(_registrations), _found_outside, &outside);
}

/* =========================================================================
 * What they call
 * ========================================================================= */

static void _add(Search *s, int function, Reach reach)
{
    if (s->reach[function].handler >= 0) return;
    s->reach[function] = reach;
    s->queue[s->count++] = function;
}

static void _add_handler(int function, void *ctx)
{
    _add((Search *)ctx, function, (Reach){ function, -1, true, true });
}

/* A function that asks where it runs may make any of its calls only in a task.
 * Which definition of a name goes with which other code is not known either. */
static void _follow(Search *s, bool certain)
{
    const FileIndex *index = s->index;
    for (size_t q = 0; q < s->count; q++) {
        int id = s->queue[q];
        const EmbeddedFunction *function = &index->functions[id];
        if (certain && tests_context(index, function, function->node->data.func_def.body)) continue;
        for (size_t c = 0; c < function->call_count; c++) {
            int target = index->calls[function->first_call + c].target;
            for (; target >= 0; target = index->functions[target].next_same)
                if (!certain || !index->functions[target].has_twin)
                    _add(s, target, (Reach){ s->reach[id].handler, id, certain, true });
        }
    }
}

static void _note_value(CioptNode *node, void *ctx)
{
    Search *s = (Search *)ctx;
    if (node->type == CIOPT_NODE_IDENTIFIER)
        for (int i = find_function(s->index, node->data.identifier.name); i >= 0;
             i = s->index->functions[i].next_same)
            s->is_value[i] = true;
    ciopt_node_visit_children(node, _note_value, s);
}

/* Take away is_exclusive from what a function outside the interrupts calls. */
static bool _exclude_callees(Search *s, size_t id)
{
    const EmbeddedFunction *function = &s->index->functions[id];
    bool changed = false;
    for (size_t c = 0; c < function->call_count; c++) {
        int target = s->index->calls[function->first_call + c].target;
        for (; target >= 0; target = s->index->functions[target].next_same) {
            Reach *reach = &s->reach[target];
            if (!reach->is_exclusive || reach->caller < 0) continue;
            reach->is_exclusive = false;
            changed = true;
        }
    }
    return changed;
}

static void _find_exclusive(Search *s)
{
    size_t count = s->index->count;
    _note_value(s->index->program, s);
    for (size_t i = 0; i < count; i++)
        if (s->is_value[i] && s->reach[i].caller >= 0) s->reach[i].is_exclusive = false;
    bool changed = true;
    for (int pass = 0; changed && pass < MAX_PASSES; pass++) {
        changed = false;
        for (size_t i = 0; i < count; i++)
            if (!s->reach[i].is_exclusive && _exclude_callees(s, i)) changed = true;
    }
    for (size_t i = 0; changed && i < count; i++)
        if (s->reach[i].caller >= 0) s->reach[i].is_exclusive = false;
}

Reach *find_reach(const FileIndex *index)
{
    Search s = { .index = index };
    s.reach = (Reach *)malloc(index->count * sizeof(Reach) + 1);
    s.is_value = (bool *)calloc(index->count + 1, sizeof(bool));
    s.queue = (int *)malloc(index->count * sizeof(int) + 1);
    if (s.reach && s.is_value && s.queue) {
        for (size_t i = 0; i < index->count; i++) s.reach[i] = (Reach){ -1, -1, false, false };
        find_handlers(index, _add_handler, &s);
        if (s.count > 0) {
            _follow(&s, true);
            _follow(&s, false);
            _find_exclusive(&s);
        }
    } else {
        free(s.reach);
        s.reach = NULL;
    }
    free(s.is_value);
    free(s.queue);
    return s.reach;
}
