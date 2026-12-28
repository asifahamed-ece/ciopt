#include "links.h"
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
    calls->values = hashmap_create(0);
    calls->obscured = hashmap_create(0);
    calls->count = calls->functions ? function_count : 0;
    if (calls->path && calls->functions && calls->macros && calls->values && calls->obscured) return calls;
    file_calls_free(calls);
    return NULL;
}

static void _free_names(char **names, size_t count)
{
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

static void _free_list(CallList *list)
{
    for (size_t i = 0; i < list->count; i++) free(list->items[i].name);
    free(list->items);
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
        _free_list(&f->steps);
        _free_list(&f->callees);
        _free_list(&f->must_return);
        _free_names(f->conditions, f->condition_count);
        _free_names(f->writes, f->write_count);
        free(f->issues);
        free(f->name);
    }
    for (size_t i = 0; i < calls->variable_count; i++) free(calls->variables[i].name);
    for (size_t i = 0; i < calls->loop_count; i++)
        _free_names(calls->loops[i].flags, calls->loops[i].flag_count);
    _free_names(calls->handlers, calls->handler_count);
    _free_names(calls->tasks, calls->task_count);
    hashmap_free(calls->macros, NULL);
    hashmap_free(calls->values, NULL);
    hashmap_free(calls->obscured, NULL);
    free(calls->variables);
    free(calls->loops);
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

bool call_list_add(CallList *list, CallStep step)
{
    for (size_t i = 0; i < list->count; i++) {
        const CallStep *known = &list->items[i];
        if (known->target == step.target && known->uncertain == step.uncertain &&
            known->conditions == step.conditions &&
            (!step.name || strcmp(known->name, step.name) == 0)) return true;
    }
    void *grown = _grow(list->items, list->count, &list->capacity, sizeof(CallStep));
    if (!grown) return false;
    list->items = (CallStep *)grown;
    if (step.name && !(step.name = strdup(step.name))) return false;
    list->items[list->count++] = step;
    return true;
}

bool file_calls_add_variable(FileCalls *calls, SharedVariable variable)
{
    void *grown = _grow(calls->variables, calls->variable_count, &calls->variable_capacity,
                        sizeof(SharedVariable));
    if (!grown) return false;
    calls->variables = (SharedVariable *)grown;
    if (!(variable.name = strdup(variable.name))) return false;
    calls->variables[calls->variable_count++] = variable;
    return true;
}

bool file_calls_add_loop(FileCalls *calls, WaitingLoop loop)
{
    void *grown = _grow(calls->loops, calls->loop_count, &calls->loop_capacity, sizeof(WaitingLoop));
    if (!grown) {
        _free_names(loop.flags, loop.flag_count);
        return false;
    }
    calls->loops = (WaitingLoop *)grown;
    calls->loops[calls->loop_count++] = loop;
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

const char *path_file_name(const char *path)
{
    const char *name = path;
    for (; *path; path++)
        if (*path == '/' || *path == '\\') name = path + 1;
    return name;
}

/* =========================================================================
 * Links between the files
 * ========================================================================= */

#define AMBIGUOUS ((void *)(intptr_t)-1)

int links_find(const Links *l, const char *name)
{
    void *found = hashmap_get(l->by_name, name);
    return found && found != AMBIGUOUS ? (int)(intptr_t)found - 1 : -1;
}

bool links_is_ambiguous(const Links *l, const char *name)
{
    return hashmap_get(l->by_name, name) == AMBIGUOUS;
}

int links_target(const Links *l, int id, const CallStep *step)
{
    return step->target >= 0 ? l->first[l->functions[id].file] + step->target
                             : links_find(l, step->name);
}

int links_next_same(const Links *l, int id)
{
    int next = l->functions[id].calls->next_same;
    return next >= 0 ? l->first[l->functions[id].file] + next : -1;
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

/* =========================================================================
 * What runs in an interrupt
 * ========================================================================= */

typedef struct {
    bool seen;
    bool uncertain;         /* came through one of several definitions */
    int caller;             /* the function that led here, or -1 for a handler */
    int handler;            /* the function the path starts with */
    int depth;
} Visit;

typedef struct {
    Links *links;
    Visit *visits;
    int *queue;             /* functions in the order they were reached */
    int count;
    bool across_files;
} Walk;

/* The first visit has the shortest path, because the queue is in that order. */
static void _add_visit(Walk *w, int id, Visit visit)
{
    if (w->visits[id].seen) return;
    visit.seen = true;
    w->visits[id] = visit;
    w->queue[w->count++] = id;
}

/* id and the other definitions of the name in its file */
static void _follow(Walk *w, int id, Visit visit)
{
    for (; id >= 0; id = links_next_same(w->links, id))
        if (!visit.uncertain || !w->links->functions[id].calls->has_twin) _add_visit(w, id, visit);
}

/* The conditions that ask, in another file, whether an interrupt is running */
static ConditionSet _context_tests(const Links *l, const FunctionCalls *calls)
{
    ConditionSet tests = 0;
    for (size_t i = 0; i < calls->condition_count; i++) {
        int id = links_find(l, calls->conditions[i]);
        if (id >= 0 && l->functions[id].calls->tests_context) tests |= CONDITION_BIT(i);
    }
    return tests;
}

static void _follow_steps(Walk *w, int id, ConditionSet tests)
{
    const CallList *steps = &w->links->functions[id].calls->steps;
    for (size_t i = 0; i < steps->count; i++) {
        const CallStep *step = &steps->items[i];
        int target = step->target >= 0 || w->across_files ? links_target(w->links, id, step) : -1;
        if (target < 0 || (step->conditions & tests)) continue;
        Visit visit = w->visits[id];
        visit.caller = id;
        visit.depth++;
        visit.uncertain = visit.uncertain || step->uncertain;
        _follow(w, target, visit);
    }
}

/* =========================================================================
 * Reporting
 * ========================================================================= */

/* A name in the path, with its file where that is not the one before */
static bool _append_step(const Walk *w, StringBuilder *path, int id, int *file)
{
    const Function *f = &w->links->functions[id];
    bool changed = w->across_files && f->file != *file;
    *file = f->file;
    return sb_append(path, f->calls->name) == 0 &&
           (!changed || sb_appendf(path, " (%s)", path_file_name(w->links->files[f->file]->path)) == 0) &&
           sb_append(path, " -> ") == 0;
}

/* "handler -> helper -> call". Long paths keep only the handler and the end. */
static StringBuilder *_call_path(const Walk *w, int id, const char *call)
{
    StringBuilder *path = sb_create();
    int ids[MAX_PATH_NAMES], file = -1;
    size_t count = 0, limit = MAX_PATH_NAMES;
    bool ok = path != NULL;
    if (!ok) return NULL;
    if (w->visits[id].depth >= MAX_PATH_NAMES) {
        ok = _append_step(w, path, w->visits[id].handler, &file) && sb_append(path, "... -> ") == 0;
        limit--;
    }
    for (int i = id; i >= 0 && count < limit; i = w->visits[i].caller) ids[count++] = i;
    while (ok && count > 0) ok = _append_step(w, path, ids[--count], &file);
    if (ok && sb_append(path, call) == 0) return path;
    sb_free(path, NULL);
    return NULL;
}

static void _report(Walk *w, int id, ConditionSet tests)
{
    FunctionCalls *calls = w->links->functions[id].calls;
    if (calls->is_reported) return;
    calls->is_reported = true;
    for (size_t i = 0; i < calls->issue_count; i++) {
        const InterruptIssue *issue = &calls->issues[i];
        if (issue->conditions & tests) continue;
        StringBuilder *path = _call_path(w, id, issue->call);
        if (!path || !calls->patterns ||
            pattern_analysis_add_embedded(calls->patterns, issue->rule, issue->severity, issue->lineno,
                                          issue->end_lineno, issue->description, issue->advice,
                                          sb_to_string(path)) != 0)
            w->links->failed = true;
        if (path) sb_free(path, NULL);
    }
}

static void _spread(Walk *w, bool across_files)
{
    Links *l = w->links;
    memset(w->visits, 0, (size_t)l->count * sizeof(Visit));
    w->count = 0;
    w->across_files = across_files;
    for (int id = 0; id < l->count; id++)
        if (l->functions[id].calls->is_handler) _add_visit(w, id, (Visit){ .caller = -1, .handler = id });
    for (size_t f = 0; across_files && f < l->file_count; f++)
        for (size_t i = 0; i < l->files[f]->handler_count; i++) {
            int id = links_find(l, l->files[f]->handlers[i]);
            _follow(w, id, (Visit){ .caller = -1, .handler = id });
        }
    for (int i = 0; i < w->count && !l->failed; i++) {
        int id = w->queue[i];
        ConditionSet tests = _context_tests(l, l->functions[id].calls);
        _report(w, id, tests);
        _follow_steps(w, id, tests);
    }
}

static void _report_interrupt_calls(Links *l)
{
    Walk w = { .links = l };
    w.visits = (Visit *)calloc((size_t)l->count, sizeof(Visit));
    w.queue = (int *)calloc((size_t)l->count, sizeof(int));
    if (w.visits && w.queue) {
        _spread(&w, false);
        if (l->file_count > 1) _spread(&w, true);
    } else {
        l->failed = true;
    }
    free(w.visits);
    free(w.queue);
}

/* =========================================================================
 * All rules
 * ========================================================================= */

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

int report_linked_findings(FileCalls **files, size_t count)
{
    size_t total = 0;
    for (size_t f = 0; f < count; f++) total += files[f]->count;
    if (total == 0) return 0;
    if (total >= INT_MAX) return -1;
    if (count > 1) qsort(files, count, sizeof(*files), _compare_files);

    Links l = { .files = files, .file_count = count, .count = (int)total };
    l.functions = (Function *)calloc(total, sizeof(Function));
    l.first = (int *)calloc(count, sizeof(int));
    l.by_name = hashmap_create(0);
    l.failed = !l.functions || !l.first || !l.by_name;
    if (!l.failed) {
        _add_functions(&l);
        _report_interrupt_calls(&l);
        report_linked_tasks(&l);
        if (count > 1) report_linked_flags(&l);
    }
    free(l.functions);
    free(l.first);
    hashmap_free(l.by_name, NULL);
    return l.failed ? -1 : 0;
}
