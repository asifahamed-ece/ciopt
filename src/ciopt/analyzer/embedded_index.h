#ifndef CIOPT_EMBEDDED_INDEX_H
#define CIOPT_EMBEDDED_INDEX_H

#include <stdbool.h>
#include <stddef.h>
#include "../config.h"
#include "../parser/ast.h"
#include "../utils/hashmap.h"
#include "call_graph.h"
#include "pattern_matcher.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * What the interrupt and RTOS checks need to know about a file: its functions,
 * the calls in them, and what a condition can evaluate to.
 *============================================================================*/

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

/* A call, with macros of this file seen through where that is possible */
typedef struct {
    const CioptNode *node;
    const char *name;       /* as written; NULL for a call through a pointer */
    int target;             /* a function of this file, or -1 */
    const char *api;        /* the outside function called, or NULL if not known */
    const CioptNode *call;  /* the call with its arguments, perhaps from a macro */
    bool is_macro;
} CallSite;

typedef struct {
    CioptNode *node;
    const char *name;
    size_t first_call;      /* its calls are consecutive */
    size_t call_count;
    HashMap *variables;     /* name -> VariableFlags */
    int next_same;          /* another definition of the same name, or -1 */
    bool has_twin;          /* defined more than once, as in #if branches */
    bool tests_context;     /* returns whether it runs in an interrupt */
} EmbeddedFunction;

typedef struct {
    CioptNode *program;
    EmbeddedFunction *functions;
    size_t count;
    CallSite *calls;
    size_t call_count;
    size_t call_capacity;
    HashMap *by_name;
    HashMap *globals;       /* variables at file scope */
    HashMap *noreturns;     /* functions declared as never returning */
    HashMap *expansions;    /* macro name -> its parsed body */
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

/* Returns false when out of memory; free the index in both cases. */
bool file_index_build(FileIndex *index, CioptNode *program, const AnalysisConfig *config,
                      PatternAnalysis **patterns, size_t count);
void file_index_free(FileIndex *index);

/* A function of this file by name, or -1. */
int find_function(const FileIndex *index, const char *name);

typedef struct {
    const char *name;
    size_t argument;
} FunctionTaker;

/* Call found(function, ctx) for each function of this file that is passed, as
 * f, &f or (type)f, in that argument of a call to one of the takers. */
void find_passed_functions(const FileIndex *index, const FunctionTaker *takers, size_t count,
                           void (*found)(int function, void *ctx), void *ctx);

/* The same, by name, also for functions that this file does not define. */
void find_passed_names(const FileIndex *index, const FunctionTaker *takers, size_t count,
                       void (*found)(const char *name, void *ctx), void *ctx);

/* What a call, or a macro without parameters that is one, calls. */
CallSite resolve_call(FileIndex *index, const EmbeddedFunction *function, const CioptNode *node);

/* Does a macro contain a word that passes the test, itself or through others? */
typedef bool (*WordTest)(const char *word, bool is_call);
bool macro_has_word(const FileIndex *index, const char *macro, WordTest test);
bool is_context_word(const char *word, bool is_call);

/* Is this name a parameter or local variable of the function? */
bool is_local(const EmbeddedFunction *function, const char *name);

/* A local that keeps the value it was given. */
bool is_unchanged_local(const EmbeddedFunction *function, const char *name);

const CioptNode *without_casts(const CioptNode *node);
bool name_in(const char *name, const char *const *names, size_t count);

/* A pattern that ends in * stands for all names that begin like it. */
bool matches_name(const char *pattern, const char *name);

/* Is one of these lower-case words anywhere in the name, in any case? */
bool contains_word(const char *name, const char *const *words, size_t count);

/* Does this expression ask whether an interrupt is running? */
bool tests_context(const FileIndex *index, const EmbeddedFunction *function, CioptNode *node);

/* Does this expression use a parameter, or a variable that was set from one? */
bool depends_on_parameter(const EmbeddedFunction *function, CioptNode *node);

/* What a constant expression or a timeout comes to. */
Value evaluate(const EmbeddedFunction *function, const CioptNode *node);

/* Is this argument of the call certainly a wait of more than 0? */
bool waits(FileIndex *index, const EmbeddedFunction *function, const CallSite *site, size_t argument);

void report_finding(FileIndex *index, size_t function, const char *rule, PatternSeverity severity,
                    int lineno, int end_lineno, const char *description,
                    const char *suggestion, const char *call_path);

/* The rules. What other files decide goes to calls. The summary of the interrupt
 * calls comes first: it describes the functions. Memory problems are recorded in
 * index->failed. */
void summarize_interrupt_calls(FileIndex *index, FileCalls *calls);
void check_critical_sections(FileIndex *index);
void summarize_tasks(FileIndex *index, FileCalls *calls);
void check_missing_volatile(FileIndex *index, FileCalls *calls);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_EMBEDDED_INDEX_H */
