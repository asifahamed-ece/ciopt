#include "links.h"
#include "../utils/string_builder.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * missing_volatile: a loop waits in one file, an interrupt writes in another
 * ========================================================================= */

/* How a function is reached from the interrupts, in all files */
typedef struct {
    int handler;                /* the handler a path here starts with, or -1 */
    bool is_root;               /* a handler itself */
    bool is_certain;            /* nothing on the path asks where the code runs */
    bool is_exclusive;          /* only interrupts call it */
} Reach;

/* A variable that a loop waits for */
typedef struct {
    const char *name;
    int file;                   /* the file of a static one, or -1 */
    int defined_in;             /* the file that defines it, or -1 */
    bool is_suspect;
    int writer;                 /* a function that writes it in an interrupt, or -1 */
    size_t next;                /* position + 1 of another one with this name, or 0 */
} Flag;

typedef struct {
    Links *links;
    HashMap *by_name;           /* name -> position + 1 in flags */
    Flag *flags;
    size_t count, capacity;
    Reach *reach;
    int *queue;
    int queued;
    HashMap *maybe_reached;     /* names called in an interrupt that several files define */
} Search;

/* =========================================================================
 * The variables
 * ========================================================================= */

static const SharedVariable *_own_variable(const FileCalls *file, const char *name)
{
    for (size_t i = 0; i < file->variable_count; i++)
        if (strcmp(file->variables[i].name, name) == 0) return &file->variables[i];
    return NULL;
}

static Flag *_first_flag(const Search *s, const char *name)
{
    size_t found = (size_t)(uintptr_t)hashmap_get(s->by_name, name);
    return found > 0 ? &s->flags[found - 1] : NULL;
}

static Flag *_next_flag(const Search *s, const Flag *flag)
{
    return flag->next > 0 ? &s->flags[flag->next - 1] : NULL;
}

/* The variable that this name stands for in the file, or NULL. */
static Flag *_find_flag(const Search *s, int file, const char *name)
{
    Flag *flag = _first_flag(s, name);
    if (!flag) return NULL;
    const SharedVariable *own = _own_variable(s->links->files[file], name);
    int wanted = own && own->is_static ? file : -1;
    while (flag && flag->file != wanted) flag = _next_flag(s, flag);
    return flag;
}

static void _add_flag(Search *s, int file, const char *name)
{
    if (_find_flag(s, file, name)) return;
    if (s->count == s->capacity) {
        size_t capacity = s->capacity ? s->capacity * 2 : 16;
        Flag *grown = (Flag *)realloc(s->flags, capacity * sizeof(Flag));
        if (!grown) { s->links->failed = true; return; }
        s->flags = grown;
        s->capacity = capacity;
    }
    const SharedVariable *own = _own_variable(s->links->files[file], name);
    bool is_static = own && own->is_static;
    s->flags[s->count++] = (Flag){
        .name = name, .file = is_static ? file : -1, .defined_in = is_static ? file : -1,
        .is_suspect = !is_static || own->is_suspect, .writer = -1,
        .next = (size_t)(uintptr_t)hashmap_get(s->by_name, name) };
    if (hashmap_put(s->by_name, name, (void *)(uintptr_t)s->count) != 0) s->links->failed = true;
}

static Flag *_shared_flag(const Search *s, const char *name)
{
    Flag *flag = _first_flag(s, name);
    while (flag && flag->file >= 0) flag = _next_flag(s, flag);
    return flag;
}

static void _clear_names(Search *s, const HashMap *names)
{
    size_t at = 0;
    const char *name;
    void *value;
    while (hashmap_iter(names, &at, &name, &value)) {
        Flag *flag = _shared_flag(s, name);
        if (flag) flag->is_suspect = false;
    }
}

/* Exactly one file has to define it, and none may do more with it than read
 * and write it. */
static void _judge_flags(Search *s)
{
    for (size_t f = 0; f < s->links->file_count; f++) {
        const FileCalls *file = s->links->files[f];
        for (size_t i = 0; i < file->variable_count; i++) {
            const SharedVariable *v = &file->variables[i];
            Flag *flag = v->is_static ? NULL : _shared_flag(s, v->name);
            if (!flag) continue;
            if (!v->is_suspect || (v->is_defined && flag->defined_in >= 0)) flag->is_suspect = false;
            if (v->is_defined) flag->defined_in = (int)f;
        }
        _clear_names(s, file->obscured);
        _clear_names(s, file->macros);
    }
    for (size_t i = 0; i < s->count; i++)
        if (s->flags[i].defined_in < 0) s->flags[i].is_suspect = false;
}

/* =========================================================================
 * What runs in an interrupt
 * ========================================================================= */

static void _add_reached(Search *s, int id, Reach reach)
{
    if (s->reach[id].handler >= 0) return;
    s->reach[id] = reach;
    s->queue[s->queued++] = id;
}

static void _add_handler(Search *s, int id)
{
    _add_reached(s, id, (Reach){ id, true, true, true });
}

static bool _asks_context(const Links *l, const FunctionCalls *calls)
{
    if (calls->asks_context) return true;
    for (size_t i = 0; i < calls->callees.count; i++) {
        const char *name = calls->callees.items[i].name;
        int id = name ? links_find(l, name) : -1;
        if (id >= 0 && l->functions[id].calls->tests_context) return true;
    }
    return false;
}

static void _follow_calls(Search *s, bool certain)
{
    const Links *l = s->links;
    for (int q = 0; q < s->queued && !l->failed; q++) {
        int id = s->queue[q];
        const FunctionCalls *calls = l->functions[id].calls;
        if (certain && _asks_context(l, calls)) continue;
        for (size_t i = 0; i < calls->callees.count; i++) {
            const CallStep *step = &calls->callees.items[i];
            int target = links_target(l, id, step);
            if (target < 0 && links_is_ambiguous(l, step->name) &&
                hashmap_put(s->maybe_reached, step->name, s) != 0) s->links->failed = true;
            for (; target >= 0; target = links_next_same(l, target))
                if (!certain || !l->functions[target].calls->has_twin)
                    _add_reached(s, target, (Reach){ s->reach[id].handler, false, certain, true });
        }
    }
}

static void _exclude(Search *s, int id)
{
    for (; id >= 0; id = links_next_same(s->links, id)) {
        if (s->reach[id].is_root || !s->reach[id].is_exclusive) continue;
        s->reach[id].is_exclusive = false;
        s->queue[s->queued++] = id;
    }
}

static void _exclude_names(Search *s, const HashMap *names)
{
    size_t at = 0;
    const char *name;
    void *value;
    while (hashmap_iter(names, &at, &name, &value)) _exclude(s, links_find(s->links, name));
}

/* Take away is_exclusive from what may also run outside the interrupts. */
static void _find_exclusive(Search *s)
{
    const Links *l = s->links;
    s->queued = 0;
    for (int id = 0; id < l->count; id++)
        if (s->reach[id].handler < 0) s->queue[s->queued++] = id;
    for (int id = 0; id < l->count; id++) {
        const Function *f = &l->functions[id];
        const FileCalls *file = l->files[f->file];
        if (hashmap_contains(file->values, f->calls->name) ||
            hashmap_contains(file->obscured, f->calls->name) ||
            (f->calls->is_visible && links_is_ambiguous(l, f->calls->name))) _exclude(s, id);
    }
    for (size_t f = 0; f < l->file_count; f++) {
        _exclude_names(s, l->files[f]->values);
        _exclude_names(s, l->files[f]->obscured);
    }
    for (int q = 0; q < s->queued; q++) {
        const CallList *callees = &l->functions[s->queue[q]].calls->callees;
        for (size_t i = 0; i < callees->count; i++)
            _exclude(s, links_target(l, s->queue[q], &callees->items[i]));
    }
}

static void _find_reach(Search *s)
{
    const Links *l = s->links;
    for (int id = 0; id < l->count; id++) s->reach[id] = (Reach){ -1, false, false, false };
    for (int id = 0; id < l->count; id++)
        if (l->functions[id].calls->is_handler) _add_handler(s, id);
    for (size_t f = 0; f < l->file_count; f++)
        for (size_t i = 0; i < l->files[f]->handler_count; i++)
            for (int id = links_find(l, l->files[f]->handlers[i]); id >= 0; id = links_next_same(l, id))
                _add_handler(s, id);
    _follow_calls(s, true);
    _follow_calls(s, false);
    _find_exclusive(s);
}

static void _find_writers(Search *s)
{
    for (int id = 0; id < s->links->count; id++) {
        const Function *f = &s->links->functions[id];
        const Reach *reach = &s->reach[id];
        if (!reach->is_certain || !reach->is_exclusive || f->calls->has_twin) continue;
        for (size_t i = 0; i < f->calls->write_count; i++) {
            Flag *flag = _find_flag(s, f->file, f->calls->writes[i]);
            if (flag && flag->writer < 0) flag->writer = id;
        }
    }
}

/* =========================================================================
 * The loops
 * ========================================================================= */

static bool _may_run_in_interrupt(const Search *s, int id)
{
    const FunctionCalls *calls = s->links->functions[id].calls;
    return s->reach[id].handler >= 0 ||
           (calls->is_visible && hashmap_contains(s->maybe_reached, calls->name));
}

static void _append_function(const Links *l, StringBuilder *text, int id, int file)
{
    const Function *f = &l->functions[id];
    sb_appendf(text, "%s()", f->calls->name);
    if (f->file != file) sb_appendf(text, " in %s", path_file_name(l->files[f->file]->path));
}

static void _report(Search *s, int id, const WaitingLoop *loop, const Flag *flag)
{
    Links *l = s->links;
    int file = l->functions[id].file, handler = s->reach[flag->writer].handler;
    PatternAnalysis *patterns = l->functions[id].calls->patterns;
    StringBuilder *text = sb_create();
    if (!text) { l->failed = true; return; }
    sb_appendf(text, "This loop may never see '%s' change: ", flag->name);
    _append_function(l, text, flag->writer, file);
    sb_append(text, " writes it in an interrupt");
    if (handler != flag->writer) {
        sb_append(text, " (from ");
        _append_function(l, text, handler, file);
        sb_append(text, ")");
    }
    if (sb_append(text, ", but without volatile the compiler may read it only once") != 0 || !patterns ||
        pattern_analysis_add_embedded(patterns, "missing_volatile", PATTERN_WARNING, loop->lineno,
                                      loop->end_lineno, sb_to_string(text),
                                      "Declare the variable volatile, also where it is extern. That does "
                                      "not make longer updates such as x++ atomic; protect those separately.",
                                      NULL) != 0)
        l->failed = true;
    sb_free(text, NULL);
}

static void _check_loops(Search *s)
{
    for (size_t f = 0; f < s->links->file_count; f++)
        for (size_t i = 0; i < s->links->files[f]->loop_count; i++) {
            const WaitingLoop *loop = &s->links->files[f]->loops[i];
            int id = s->links->first[f] + loop->function;
            if (_may_run_in_interrupt(s, id)) continue;
            for (size_t k = 0; k < loop->flag_count; k++) {
                const Flag *flag = _find_flag(s, (int)f, loop->flags[k]);
                if (!flag || !flag->is_suspect || flag->writer < 0) continue;
                _report(s, id, loop, flag);
                break;
            }
        }
}

/* Few projects have such loops, so start with them. */
static bool _find_flags(Search *s)
{
    for (size_t f = 0; f < s->links->file_count; f++)
        for (size_t i = 0; i < s->links->files[f]->loop_count; i++) {
            const WaitingLoop *loop = &s->links->files[f]->loops[i];
            for (size_t k = 0; k < loop->flag_count; k++) _add_flag(s, (int)f, loop->flags[k]);
        }
    _judge_flags(s);
    for (size_t i = 0; i < s->count; i++)
        if (s->flags[i].is_suspect) return true;
    return false;
}

void report_linked_flags(Links *l)
{
    Search s = { .links = l, .by_name = hashmap_create(0), .maybe_reached = hashmap_create(0) };
    if (!s.by_name || !s.maybe_reached) l->failed = true;
    if (!l->failed && _find_flags(&s)) {
        s.reach = (Reach *)malloc((size_t)l->count * sizeof(Reach));
        s.queue = (int *)malloc((size_t)l->count * sizeof(int));
        if (s.reach && s.queue) {
            _find_reach(&s);
            _find_writers(&s);
            _check_loops(&s);
        } else {
            l->failed = true;
        }
    }
    hashmap_free(s.by_name, NULL);
    hashmap_free(s.maybe_reached, NULL);
    free(s.flags);
    free(s.reach);
    free(s.queue);
}
