#include "call_graph.h"
#include "../utils/string_builder.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PATH_NAMES 10

/* =========================================================================
 * The summary of a file
 * ========================================================================= */

FileCalls *file_calls_create(const char *path, size_t function_count)
{
    FileCalls *calls = (FileCalls *)calloc(1, sizeof(FileCalls));
    if (!calls) return NULL;
    calls->path = strdup(path ? path : "");
    calls->functions = (FunctionCalls *)calloc(function_count + 1, sizeof(FunctionCalls));
    calls->macros = hashmap_create(0);
    calls->count = calls->functions ? function_count : 0;
    if (calls->path && calls->functions && calls->macros) return calls;
    file_calls_free(calls);
    return NULL;
}

static void _free_names(char **names, size_t count)
{
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

void file_calls_free(FileCalls *calls)
{
    if (!calls) return;
    for (size_t i = 0; i < calls->count; i++) {
        FunctionCalls *f = &calls->functions[i];
        for (size_t k = 0; k < f->issue_count; k++) {
            free(f->issues[k].description);
            free(f->issues[k].call);
        }
        for (size_t k = 0; k < f->step_count; k++) free(f->steps[k].name);
        _free_names(f->conditions, f->condition_count);
        free(f->issues);
        free(f->steps);
        free(f->name);
    }
    _free_names(calls->handlers, calls->handler_count);
    hashmap_free(calls->macros, NULL);
    free(calls->functions);
    free(calls->path);
    free(calls);
}

/* Make room for one more item. Returns the list, moved or not, or NULL. */
static void *_grow(void *items, size_t count, size_t *capacity, size_t size)
{
    if (count < *capacity) return items;
    size_t wanted = *capacity ? *capacity * 2 : 4;
    void *grown = realloc(items, wanted * size);
    if (grown) *capacity = wanted;
    return grown;
}

bool function_calls_add_issue(FunctionCalls *function, InterruptIssue issue)
{
    void *grown = _grow(function->issues, function->issue_count, &function->issue_capacity, sizeof(issue));
    if (!grown) return false;
    function->issues = (InterruptIssue *)grown;
    issue.description = strdup(issue.description);
    issue.call = strdup(issue.call);
    if (!issue.description || !issue.call) {
        free(issue.description);
        free(issue.call);
        return false;
    }
    function->issues[function->issue_count++] = issue;
    return true;
}

bool function_calls_add_step(FunctionCalls *function, CallStep step)
{
    for (size_t i = 0; i < function->step_count; i++) {
        const CallStep *known = &function->steps[i];
        if (known->target == step.target && known->uncertain == step.uncertain &&
            known->conditions == step.conditions &&
            (!step.name || strcmp(known->name, step.name) == 0)) return true;
    }
    void *grown = _grow(function->steps, function->step_count, &function->step_capacity, sizeof(CallStep));
    if (!grown) return false;
    function->steps = (CallStep *)grown;
    if (step.name && !(step.name = strdup(step.name))) return false;
    function->steps[function->step_count++] = step;
    return true;
}

int call_names_add(char ***names, size_t *count, const char *name)
{
    for (size_t i = 0; i < *count; i++)
        if (strcmp((*names)[i], name) == 0) return (int)i;
    char **grown = (char **)realloc(*names, (*count + 1) * sizeof(char *));
    if (!grown) return -1;
    *names = grown;
    grown[*count] = strdup(name);
    if (!grown[*count]) return -1;
    return (int)(*count)++;
}

/* =========================================================================
 * All files together. A function is a position in one long list.
 * ========================================================================= */

typedef struct {
    bool seen;
    bool uncertain;         /* came through one of several definitions */
    int caller;             /* the function that led here, or -1 for a handler */
    int handler;            /* the function the path starts with */
    int depth;
} Visit;

typedef struct {
    FunctionCalls *calls;
    int file;
} Function;

typedef struct {
    FileCalls **files;
    size_t file_count;
    Function *functions;
    int *first;             /* per file: its first function */
    HashMap *by_name;       /* what other files can call -> position + 1, or AMBIGUOUS */
    Visit *visits;
    int *queue;             /* functions in the order they were reached */
    int count;
    bool across_files;
    bool failed;
} Links;

#define AMBIGUOUS ((void *)(intptr_t)-1)

static int _find(const Links *l, const char *name)
{
    void *found = hashmap_get(l->by_name, name);
    return found && found != AMBIGUOUS ? (int)(intptr_t)found - 1 : -1;
}

static void _put(Links *l, const char *name, void *value)
{
    if (hashmap_put(l->by_name, name, value) != 0) l->failed = true;
}

/* The last definition in a file leads to the others through next_same. */
static void _add_visible(Links *l, int id)
{
    const Function *f = &l->functions[id];
    void *known = hashmap_get(l->by_name, f->calls->name);
    bool is_other_file = known && known != AMBIGUOUS &&
                         l->functions[(int)(intptr_t)known - 1].file != f->file;
    if (known == AMBIGUOUS || is_other_file) _put(l, f->calls->name, AMBIGUOUS);
    else _put(l, f->calls->name, (void *)(intptr_t)(id + 1));
}

static void _hide_macros(Links *l, const HashMap *macros)
{
    size_t at = 0;
    const char *name;
    void *value;
    while (hashmap_iter(macros, &at, &name, &value))
        if (hashmap_contains(l->by_name, name)) _put(l, name, AMBIGUOUS);
}

/* The first visit has the shortest path, because the queue is in that order. */
static void _add_visit(Links *l, int id, Visit visit)
{
    if (l->visits[id].seen) return;
    visit.seen = true;
    l->visits[id] = visit;
    l->queue[l->count++] = id;
}

static void _add_handler(Links *l, int id)
{
    _add_visit(l, id, (Visit){ .caller = -1, .handler = id });
}

/* id and the other definitions of the name in its file */
static void _follow(Links *l, int id, Visit visit)
{
    int first = l->first[l->functions[id].file];
    for (int i = id - first; i >= 0; i = l->functions[first + i].calls->next_same)
        if (!visit.uncertain || !l->functions[first + i].calls->has_twin) _add_visit(l, first + i, visit);
}

/* The conditions that ask, in another file, whether an interrupt is running */
static ConditionSet _context_tests(const Links *l, const FunctionCalls *calls)
{
    ConditionSet tests = 0;
    for (size_t i = 0; i < calls->condition_count; i++) {
        int id = _find(l, calls->conditions[i]);
        if (id >= 0 && l->functions[id].calls->tests_context) tests |= CONDITION_BIT(i);
    }
    return tests;
}

static void _follow_steps(Links *l, int id, ConditionSet tests)
{
    const Function *f = &l->functions[id];
    for (size_t i = 0; i < f->calls->step_count; i++) {
        const CallStep *step = &f->calls->steps[i];
        int target = step->target >= 0 ? l->first[f->file] + step->target
                   : l->across_files ? _find(l, step->name) : -1;
        if (target < 0 || (step->conditions & tests)) continue;
        Visit visit = l->visits[id];
        visit.caller = id;
        visit.depth++;
        visit.uncertain = visit.uncertain || step->uncertain;
        _follow(l, target, visit);
    }
}

/* =========================================================================
 * Reporting
 * ========================================================================= */

static const char *_file_name(const char *path)
{
    const char *name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') name = path + 1;
    return name;
}

/* A name in the path, with its file where that is not the one before */
static bool _append_step(const Links *l, StringBuilder *path, int id, int *file)
{
    const Function *f = &l->functions[id];
    bool changed = l->across_files && f->file != *file;
    *file = f->file;
    return sb_append(path, f->calls->name) == 0 &&
           (!changed || sb_appendf(path, " (%s)", _file_name(l->files[f->file]->path)) == 0) &&
           sb_append(path, " -> ") == 0;
}

/* "handler -> helper -> call". Long paths keep only the handler and the end. */
static StringBuilder *_call_path(const Links *l, int id, const char *call)
{
    StringBuilder *path = sb_create();
    int ids[MAX_PATH_NAMES], file = -1;
    size_t count = 0, limit = MAX_PATH_NAMES;
    bool ok = path != NULL;
    if (!ok) return NULL;
    if (l->visits[id].depth >= MAX_PATH_NAMES) {
        ok = _append_step(l, path, l->visits[id].handler, &file) && sb_append(path, "... -> ") == 0;
        limit--;
    }
    for (int i = id; i >= 0 && count < limit; i = l->visits[i].caller) ids[count++] = i;
    while (ok && count > 0) ok = _append_step(l, path, ids[--count], &file);
    if (ok && sb_append(path, call) == 0) return path;
    sb_free(path, NULL);
    return NULL;
}

static void _report(Links *l, int id, ConditionSet tests)
{
    FunctionCalls *calls = l->functions[id].calls;
    if (calls->is_reported) return;
    calls->is_reported = true;
    for (size_t i = 0; i < calls->issue_count; i++) {
        const InterruptIssue *issue = &calls->issues[i];
        if (issue->conditions & tests) continue;
        StringBuilder *path = _call_path(l, id, issue->call);
        if (!path || !calls->patterns ||
            pattern_analysis_add_embedded(calls->patterns, issue->rule, issue->severity, issue->lineno,
                                          issue->end_lineno, issue->description, issue->advice,
                                          sb_to_string(path)) != 0)
            l->failed = true;
        if (path) sb_free(path, NULL);
    }
}

static void _spread(Links *l, bool across_files, int total)
{
    memset(l->visits, 0, (size_t)total * sizeof(Visit));
    l->count = 0;
    l->across_files = across_files;
    for (int id = 0; id < total; id++)
        if (l->functions[id].calls->is_handler) _add_handler(l, id);
    for (size_t f = 0; across_files && f < l->file_count; f++)
        for (size_t i = 0; i < l->files[f]->handler_count; i++) {
            int id = _find(l, l->files[f]->handlers[i]);
            if (id >= 0) _follow(l, id, (Visit){ .caller = -1, .handler = id });
        }
    for (int i = 0; i < l->count && !l->failed; i++) {
        int id = l->queue[i];
        ConditionSet tests = _context_tests(l, l->functions[id].calls);
        _report(l, id, tests);
        _follow_steps(l, id, tests);
    }
}

static int _compare_files(const void *a, const void *b)
{
    return strcmp((*(FileCalls *const *)a)->path, (*(FileCalls *const *)b)->path);
}

static void _add_functions(Links *l)
{
    int id = 0;
    for (size_t f = 0; f < l->file_count; f++) {
        l->first[f] = id;
        for (size_t i = 0; i < l->files[f]->count; i++, id++) {
            l->functions[id] = (Function){ &l->files[f]->functions[i], (int)f };
            if (l->functions[id].calls->is_visible) _add_visible(l, id);
        }
    }
    for (size_t f = 0; f < l->file_count; f++) _hide_macros(l, l->files[f]->macros);
}

int report_interrupt_calls(FileCalls **files, size_t count)
{
    size_t total = 0;
    for (size_t f = 0; f < count; f++) total += files[f]->count;
    if (total == 0) return 0;
    if (total >= INT_MAX) return -1;
    if (count > 1) qsort(files, count, sizeof(*files), _compare_files);

    Links l = { .files = files, .file_count = count };
    l.functions = (Function *)calloc(total, sizeof(Function));
    l.first = (int *)calloc(count, sizeof(int));
    l.visits = (Visit *)calloc(total, sizeof(Visit));
    l.queue = (int *)calloc(total, sizeof(int));
    l.by_name = hashmap_create(0);
    l.failed = !l.functions || !l.first || !l.visits || !l.queue || !l.by_name;
    if (!l.failed) {
        _add_functions(&l);
        _spread(&l, false, (int)total);
        if (count > 1) _spread(&l, true, (int)total);
    }
    free(l.functions);
    free(l.first);
    free(l.visits);
    free(l.queue);
    hashmap_free(l.by_name, NULL);
    return l.failed ? -1 : 0;
}
