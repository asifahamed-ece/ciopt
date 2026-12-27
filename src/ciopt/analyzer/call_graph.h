#ifndef CIOPT_CALL_GRAPH_H
#define CIOPT_CALL_GRAPH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../utils/hashmap.h"
#include "pattern_matcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Which functions run in an interrupt. Each file leaves a summary that does not
 * need its syntax tree; the summaries of a run are then linked by name.
 *============================================================================*/

/* The conditions that decide whether code runs: bit i stands for conditions[i]
 * of the function, the last bit for all from there on. */
typedef uint64_t ConditionSet;
#define CONDITION_BIT(i) (UINT64_C(1) << ((i) < 63 ? (i) : 63))

/* What is wrong if the function runs in an interrupt */
typedef struct {
    const char *rule;
    PatternSeverity severity;
    int lineno;
    int end_lineno;
    char *description;
    const char *advice;
    char *call;             /* the end of the call path */
    ConditionSet conditions;
} InterruptIssue;

typedef struct {
    int target;             /* a function of the same file, or -1 */
    char *name;             /* a function outside the file, or NULL */
    bool uncertain;         /* only some of several definitions make this call */
    ConditionSet conditions;
} CallStep;

typedef struct {
    char *name;
    PatternAnalysis *patterns;      /* where findings go; not owned */
    InterruptIssue *issues;
    size_t issue_count, issue_capacity;
    CallStep *steps;
    size_t step_count, step_capacity;
    char **conditions;      /* outside functions that a condition calls */
    size_t condition_count;
    int next_same;          /* another definition in this file, or -1 */
    bool has_twin;
    bool is_handler;
    bool is_visible;        /* other files can call it */
    bool tests_context;     /* returns whether it runs in an interrupt */
    bool is_reported;
} FunctionCalls;

typedef struct {
    char *path;
    FunctionCalls *functions;
    size_t count;
    char **handlers;        /* outside functions that are registered here */
    size_t handler_count;
    HashMap *macros;        /* names that may hide a function */
} FileCalls;

FileCalls *file_calls_create(const char *path, size_t function_count);
void file_calls_free(FileCalls *calls);

/* These copy their texts, except rule and advice, and add no name or step twice. They return false when out of memory. */
bool function_calls_add_issue(FunctionCalls *function, InterruptIssue issue);
bool function_calls_add_step(FunctionCalls *function, CallStep step);

/* Returns the position of the name, or -1 when out of memory. */
int call_names_add(char ***names, size_t *count, const char *name);

/* Report what runs in an interrupt. Sorts the files by path. Returns 0, or -1
 * when out of memory. */
int report_interrupt_calls(FileCalls **files, size_t count);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_CALL_GRAPH_H */
