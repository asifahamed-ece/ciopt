#include "links.h"
#include "../utils/string_builder.h"
#include <stdlib.h>

/* =========================================================================
 * task_returns: tasks that another file starts, or that call other files
 * ========================================================================= */

typedef enum { NOT_ASKED = 0, ASKED, COMES_BACK, STAYS } Answer;

typedef struct {
    Links *links;
    unsigned char *answers;     /* Answer per function */
} Search;

static bool _comes_back(Search *s, int id);

/* Do all calls come back that the function depends on? A function that no file
 * of the run defines counts as one that does. */
static bool _calls_come_back(Search *s, int id)
{
    const CallList *calls = &s->links->functions[id].calls->must_return;
    for (size_t i = 0; i < calls->count; i++)
        for (int target = links_target(s->links, id, &calls->items[i]); target >= 0;
             target = links_next_same(s->links, target))
            if (!_comes_back(s, target)) return false;
    return true;
}

static bool _comes_back(Search *s, int id)
{
    if (s->answers[id] != NOT_ASKED) return s->answers[id] != STAYS;
    s->answers[id] = ASKED;
    bool comes_back = s->links->functions[id].calls->comes_back && _calls_come_back(s, id);
    s->answers[id] = comes_back ? COMES_BACK : STAYS;
    return comes_back;
}

static void _report(Search *s, int id, const char *starter)
{
    FunctionCalls *calls = s->links->functions[id].calls;
    if (calls->return_line == 0 || !_calls_come_back(s, id)) return;
    StringBuilder *text = sb_create();
    if (text) {
        sb_append(text, "This task function ");
        if (starter) sb_appendf(text, "(started in %s) ", path_file_name(starter));
    }
    if (!text || sb_append(text, "can return, which a FreeRTOS task must never do") != 0 || !calls->patterns ||
        pattern_analysis_add_embedded(calls->patterns, "task_returns", PATTERN_CRITICAL,
                                      calls->return_line, calls->return_line, sb_to_string(text),
                                      "Loop forever, or call vTaskDelete(NULL) before the function ends.",
                                      NULL) != 0)
        s->links->failed = true;
    if (text) sb_free(text, NULL);
}

void report_linked_tasks(Links *l)
{
    Search s = { l, (unsigned char *)calloc((size_t)l->count, 1) };
    if (!s.answers) { l->failed = true; return; }
    for (int id = 0; id < l->count && !l->failed; id++)
        if (l->functions[id].calls->is_task) _report(&s, id, NULL);
    for (size_t f = 0; f < l->file_count && !l->failed; f++)
        for (size_t i = 0; i < l->files[f]->task_count; i++)
            for (int id = links_find(l, l->files[f]->tasks[i]); id >= 0; id = links_next_same(l, id)) {
                FunctionCalls *calls = l->functions[id].calls;
                if (!calls->is_task) _report(&s, id, l->files[f]->path);
                calls->is_task = true;          /* report it once */
            }
    free(s.answers);
}
