#ifndef CIOPT_EMBEDDED_INDEX_H
#define CIOPT_EMBEDDED_INDEX_H

#include <stdbool.h>
#include <stddef.h>
#include "../config.h"
#include "../parser/ast.h"
#include "../utils/hashmap.h"
#include "pattern_matcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * What the interrupt and RTOS checks need to know about a file: its functions,
 * the calls in them, and what a condition can evaluate to.
 *============================================================================*/

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))
#define MAX_TRACKED_PARAMS 8

typedef struct {
    CioptNode *node;
    const char *name;       /* NULL for a call through a pointer or variable */
    int target;             /* a function of this file, or -1 */
    bool reported;
} CallSite;

typedef struct {
    CioptNode *node;
    const char *name;
    size_t first_call;      /* its calls are consecutive, in evaluation order */
    size_t call_count;
    HashMap *variables;     /* name -> VariableFlags */
    int next_same;          /* another definition of the same name, or -1 */
    bool has_twin;          /* defined more than once, as in #if branches */
    bool tests_context;     /* returns whether it runs in an interrupt */
} EmbeddedFunction;

typedef struct {
    EmbeddedFunction *functions;
    size_t count;
    CallSite *calls;
    size_t call_count;
    size_t call_capacity;
    HashMap *by_name;
    HashMap *globals;
    const AnalysisConfig *config;
    PatternAnalysis **patterns;
    bool failed;            /* out of memory */
} FileIndex;

typedef enum {
    VALUE_UNKNOWN,          /* depends on what happens at run time */
    VALUE_KNOWN,
    VALUE_UNPROVEN          /* a constant this file does not show */
} ValueKind;

typedef struct {
    ValueKind kind;
    long long number;
} Value;

/* Arguments of the call that led into a function. NULL means nothing known. */
typedef Value ArgumentValues[MAX_TRACKED_PARAMS];

/* Returns false when out of memory; free the index in both cases. */
bool file_index_build(FileIndex *index, CioptNode *program, const AnalysisConfig *config,
                      PatternAnalysis **patterns, size_t count);
void file_index_free(FileIndex *index);

/* A function of this file by name, or -1. */
int find_function(const FileIndex *index, const char *name);

/* The file's function named by an argument such as f, &f or (type)f, or -1. */
int referenced_function(const FileIndex *index, const EmbeddedFunction *from,
                        const CioptNode *argument);

/* Is this name a parameter or local variable of the function? */
bool is_local(const EmbeddedFunction *function, const char *name);

/* A local that keeps the value it was given. */
bool is_unchanged_local(const EmbeddedFunction *function, const char *name);

const CioptNode *without_casts(const CioptNode *node);
bool name_in(const char *name, const char *const *names, size_t count);

/* Does this expression ask whether an interrupt is running? */
bool tests_context(const FileIndex *index, const EmbeddedFunction *function, CioptNode *node);

Value evaluate(const EmbeddedFunction *function, const Value *arguments, const CioptNode *node);

/* The values a call passes on, or false if none of them is known. */
bool evaluate_arguments(const FileIndex *index, const EmbeddedFunction *caller,
                        const Value *arguments, const CioptNode *call, ArgumentValues out);

void report_finding(FileIndex *index, size_t function, const char *rule, PatternSeverity severity,
                    int lineno, int end_lineno, const char *description,
                    const char *suggestion, const char *call_path);

/* The rules. Memory problems are recorded in index->failed. */
void check_interrupt_calls(FileIndex *index, CioptNode *program);
void check_critical_sections(FileIndex *index);
void check_task_returns(FileIndex *index);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_EMBEDDED_INDEX_H */
