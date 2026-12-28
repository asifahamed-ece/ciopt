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
 * What the rules need to know about calls, tasks and flags between files. Each
 * file leaves a summary that does not need its syntax tree; the summaries of a
 * run are then linked by name.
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
    CallStep *items;
    size_t count, capacity;
} CallList;

typedef struct {
    char *name;
    PatternAnalysis *patterns;      /* where findings go; not owned */
    InterruptIssue *issues;
    size_t issue_count, issue_capacity;
    CallList steps;         /* the calls it makes when it runs in an interrupt */
    CallList callees;       /* all calls */
    char **writes;          /* variables at file scope */
    size_t write_count;
    char **conditions;      /* outside functions that a condition calls */
    size_t condition_count;
    int next_same;          /* another definition in this file, or -1 */
    bool has_twin;
    bool is_handler;
    bool is_visible;        /* other files can call it */
    bool tests_context;     /* returns whether it runs in an interrupt */
    bool asks_context;      /* asks that anywhere */
    bool is_reported;
    bool is_task;
    int return_line;        /* where it returns if it is a task, or 0 if that is not proven */
    bool comes_back;        /* a caller may count on it */
    CallList must_return;   /* both hold only if each of these comes back */
} FunctionCalls;

/* A variable at file scope */
typedef struct {
    char *name;
    bool is_static;
    bool is_defined;        /* not only extern */
    bool is_suspect;        /* a compiler may keep its value in a register */
} SharedVariable;

/* A loop that does nothing but wait for one of these variables to change */
typedef struct {
    int function;
    int lineno;
    int end_lineno;
    char **flags;
    size_t flag_count;
} WaitingLoop;

typedef struct {
    char *path;
    FunctionCalls *functions;
    size_t count;
    char **handlers;        /* outside functions that are registered here */
    size_t handler_count;
    char **tasks;           /* outside functions that are started as tasks here */
    size_t task_count;
    HashMap *macros;        /* names that may hide a function */
    SharedVariable *variables;
    size_t variable_count, variable_capacity;
    WaitingLoop *loops;
    size_t loop_count, loop_capacity;
    HashMap *values;        /* names used other than in a call */
    HashMap *obscured;      /* names in macros, and those whose address is taken */
} FileCalls;

FileCalls *file_calls_create(const char *path, size_t function_count);
void file_calls_free(FileCalls *calls);

/* These copy their texts, except rule and advice, and add no name or step twice.
 * They return false when out of memory. */
bool function_calls_add_issue(FunctionCalls *function, InterruptIssue issue);
bool call_list_add(CallList *list, CallStep step);
bool file_calls_add_variable(FileCalls *calls, SharedVariable variable);

/* Takes over loop.flags, also when it fails. */
bool file_calls_add_loop(FileCalls *calls, WaitingLoop loop);

/* Returns the position of the name, or -1 when out of memory. */
int call_names_add(char ***names, size_t *count, const char *name);

/* The file name in a path */
const char *path_file_name(const char *path);

/* Report what the summaries show together. Sorts the files by path. Returns 0,
 * or -1 when out of memory. */
int report_linked_findings(FileCalls **files, size_t count);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_CALL_GRAPH_H */
