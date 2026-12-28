#include "pattern_matcher.h"
#include "control_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PatternAnalysis *pattern_analysis_create(const char *func_name)
{
    PatternAnalysis *pa = (PatternAnalysis *)calloc(1, sizeof(PatternAnalysis));
    if (!pa) return NULL;
    pa->function_name = strdup(func_name);
    return pa;
}

static void _free_pattern(AntiPattern *p)
{
    free(p->name);
    free(p->description);
    free(p->suggestion);
    free(p->estimated_impact);
    free(p->call_path);
}

void pattern_analysis_free(PatternAnalysis *pa)
{
    if (!pa) return;
    free(pa->function_name);
    for (size_t i = 0; i < pa->count; i++) _free_pattern(&pa->anti_patterns[i]);
    free(pa->anti_patterns);
    free(pa);
}

int pattern_analysis_add(PatternAnalysis *pa, const char *name,
                          PatternCategory cat, PatternSeverity sev,
                          int lineno, int end_lineno,
                          const char *desc, const char *suggestion,
                          const char *impact)
{
    if (!pa) return -1;
    if (pa->count >= pa->capacity) {
        size_t new_cap = pa->capacity ? pa->capacity * 2 : 8;
        AntiPattern *new_p = (AntiPattern *)realloc(pa->anti_patterns,
            new_cap * sizeof(AntiPattern));
        if (!new_p) return -1;
        pa->anti_patterns = new_p;
        pa->capacity = new_cap;
    }
    AntiPattern *p = &pa->anti_patterns[pa->count];
    p->name = strdup(name);
    p->category = cat;
    p->severity = sev;
    p->lineno = lineno;
    p->end_lineno = end_lineno;
    p->description = strdup(desc);
    p->suggestion = strdup(suggestion);
    p->estimated_impact = strdup(impact);
    p->call_path = NULL;
    if (!p->name || !p->description || !p->suggestion || !p->estimated_impact) {
        _free_pattern(p);
        return -1;
    }

    pa->count++;
    if (sev == PATTERN_CRITICAL) pa->critical_count++;
    else if (sev == PATTERN_WARNING) pa->warning_count++;
    return 0;
}

int pattern_analysis_add_embedded(PatternAnalysis *pa, const char *name,
                                  PatternSeverity sev, int lineno, int end_lineno,
                                  const char *desc, const char *suggestion,
                                  const char *call_path)
{
    if (pattern_analysis_add(pa, name, CATEGORY_EMBEDDED, sev, lineno, end_lineno,
                             desc, suggestion, "Interrupt safety") != 0)
        return -1;
    if (!call_path) return 0;
    AntiPattern *added = &pa->anti_patterns[pa->count - 1];
    added->call_path = strdup(call_path);
    return added->call_path ? 0 : -1;
}

void pattern_analysis_remove_if(PatternAnalysis *pa,
                                bool (*silenced)(const AntiPattern *pattern, void *ctx),
                                void *ctx)
{
    if (!pa) return;
    size_t kept = 0;
    for (size_t i = 0; i < pa->count; i++) {
        AntiPattern *p = &pa->anti_patterns[i];
        if (!silenced(p, ctx)) {
            pa->anti_patterns[kept++] = *p;
            continue;
        }
        if (p->severity == PATTERN_CRITICAL) pa->critical_count--;
        else if (p->severity == PATTERN_WARNING) pa->warning_count--;
        _free_pattern(p);
    }
    pa->count = kept;
}

typedef struct {
    PatternAnalysis *pa;
    CioptNode *loop;        /* innermost loop whose passes grow with the input */
    bool guarded;           /* inside an if within that loop */
} PatternVisit;

static bool _is_call_to(const CioptNode *node, const char *name)
{
    return node && node->type == CIOPT_NODE_CALL && node->data.call.name &&
           strcmp(node->data.call.name, name) == 0;
}

static bool _is_growing_strlen(CioptNode *node, void *ctx)
{
    (void)ctx;
    return _is_call_to(node, "strlen") && node->data.call.args.count == 1 &&
           node->data.call.args.nodes[0]->type != CIOPT_NODE_STRING_LITERAL;
}

/* Is the buffer `ctx` emptied or created here? Then it does not keep growing. */
static bool _resets_buffer(CioptNode *node, void *ctx)
{
    const char *name = (const char *)ctx;
    const CioptNode *target = NULL;
    if (node->type == CIOPT_NODE_VARIABLE_DECL)
        return node->data.var_decl.name && strcmp(node->data.var_decl.name, name) == 0;
    if (node->type == CIOPT_NODE_ASSIGNMENT) {
        target = node->data.assignment.target;
        if (target && target->type == CIOPT_NODE_SUBSCRIPT) target = target->data.subscript.object;
        else if (target && target->type == CIOPT_NODE_UNARY_OP) target = target->data.unary_op.operand;
        /* buf = strcat(buf, x) keeps the contents */
        if (_is_call_to(node->data.assignment.value, "strcat")) return false;
    } else if ((_is_call_to(node, "strcpy") || _is_call_to(node, "sprintf") ||
                _is_call_to(node, "snprintf") || _is_call_to(node, "memset")) &&
               node->data.call.args.count > 0) {
        target = node->data.call.args.nodes[0];
    }
    return target && target->type == CIOPT_NODE_IDENTIFIER &&
           strcmp(target->data.identifier.name, name) == 0;
}

static void _walk_patterns(CioptNode *node, void *ctx)
{
    PatternVisit *v = (PatternVisit *)ctx;
    PatternVisit inner = *v;

    if ((_is_call_to(node, "strcat") || _is_call_to(node, "strncat")) && v->loop) {
        const CioptNode *buffer = node->data.call.args.count ? node->data.call.args.nodes[0] : NULL;
        const char *name = buffer && buffer->type == CIOPT_NODE_IDENTIFIER
            ? buffer->data.identifier.name : NULL;
        if (!name || !ciopt_any_node(ciopt_loop_body(v->loop), _resets_buffer, (void *)name))
            pattern_analysis_add(v->pa, "strcat_in_loop", CATEGORY_STRING_OPERATION,
                PATTERN_CRITICAL, node->lineno, node->end_lineno,
                "strcat() inside loop - O(n^2) string concatenation",
                "Keep a pointer to the end of the string and append there.",
                "O(n^2) -> O(n)");
    }

    /* Under an if it is most likely the usual "grow when full" */
    if (_is_call_to(node, "realloc") && v->loop && !v->guarded)
        pattern_analysis_add(v->pa, "realloc_in_loop", CATEGORY_MEMORY,
            PATTERN_WARNING, node->lineno, node->end_lineno,
            "realloc() on every pass - may copy the data O(n) times",
            "Pre-allocate memory before the loop, or double the capacity when full.",
            "O(n^2) -> O(n)");

    if (_is_call_to(node, "gets"))
        pattern_analysis_add(v->pa, "unsafe_gets", CATEGORY_SECURITY,
            PATTERN_CRITICAL, node->lineno, node->end_lineno,
            "Unsafe gets() call - buffer overflow risk",
            "Use fgets() with a size limit instead.",
            "Security fix");

    if (ciopt_node_is_loop(node->type)) {
        if (!node->constant_loop) {
            inner.loop = node;
            inner.guarded = false;
            if (ciopt_any_node(ciopt_loop_condition(node), _is_growing_strlen, NULL))
                pattern_analysis_add(v->pa, "strlen_in_loop_condition",
                    CATEGORY_ALGORITHM, PATTERN_CRITICAL,
                    node->lineno, node->end_lineno,
                    "strlen() in loop condition - O(n^2) total",
                    "Cache strlen result in a variable before the loop.",
                    "O(n^2) -> O(n)");
        }
    } else if (node->type == CIOPT_NODE_IF) {
        inner.guarded = true;
    }
    ciopt_node_visit_children(node, _walk_patterns, &inner);
}

PatternAnalysis *detect_patterns(CioptNode *func_node)
{
    if (!func_node || func_node->type != CIOPT_NODE_FUNCTION_DEF) return NULL;

    PatternAnalysis *pa = pattern_analysis_create(func_node->data.func_def.name);
    if (!pa) return NULL;

    PatternVisit visit = { pa, NULL, false };
    if (func_node->data.func_def.body)
        _walk_patterns(func_node->data.func_def.body, &visit);
    return pa;
}
