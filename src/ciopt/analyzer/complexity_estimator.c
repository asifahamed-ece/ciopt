#include "complexity_estimator.h"
#include "control_flow.h"
#include "../utils/hashmap.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Cost arithmetic: n^n_power * (log n)^log_power, or something larger
 * ========================================================================= */

typedef enum { GROWTH_POLYNOMIAL, GROWTH_EXPONENTIAL, GROWTH_FACTORIAL, GROWTH_UNKNOWN } Growth;

typedef struct {
    Growth growth;
    int n_power;
    int log_power;
} Cost;

static const Cost COST_1 = { GROWTH_POLYNOMIAL, 0, 0 };
static const Cost COST_LOG_N = { GROWTH_POLYNOMIAL, 0, 1 };
static const Cost COST_N = { GROWTH_POLYNOMIAL, 1, 0 };
static const Cost COST_N_LOG_N = { GROWTH_POLYNOMIAL, 1, 1 };
static const Cost COST_N_SQUARED = { GROWTH_POLYNOMIAL, 2, 0 };
static const Cost COST_EXPONENTIAL = { GROWTH_EXPONENTIAL, 0, 0 };
static const Cost COST_FACTORIAL = { GROWTH_FACTORIAL, 0, 0 };
static const Cost COST_UNKNOWN = { GROWTH_UNKNOWN, 0, 0 };

static Cost _max(Cost a, Cost b)
{
    if (a.growth != b.growth) return a.growth > b.growth ? a : b;
    if (a.n_power != b.n_power) return a.n_power > b.n_power ? a : b;
    return a.log_power >= b.log_power ? a : b;
}

static Cost _times(Cost a, Cost b)
{
    Cost product = { a.growth > b.growth ? a.growth : b.growth,
                     a.n_power + b.n_power, a.log_power + b.log_power };
    if (product.n_power > 100) product.n_power = 100;
    if (product.log_power > 100) product.log_power = 100;
    return product;
}

static bool _is_constant(Cost c)
{
    return c.growth == GROWTH_POLYNOMIAL && c.n_power == 0 && c.log_power == 0;
}

static ComplexityClass _to_class(Cost c)
{
    if (c.growth == GROWTH_UNKNOWN) return COMPLEXITY_UNKNOWN;
    if (c.growth == GROWTH_FACTORIAL) return COMPLEXITY_O_N_FACTORIAL;
    if (c.growth == GROWTH_EXPONENTIAL) return COMPLEXITY_O_2_N;
    /* Round a class that cannot be shown up to the next one that can */
    if (c.n_power == 0) return c.log_power == 0 ? COMPLEXITY_O_1 :
                               c.log_power == 1 ? COMPLEXITY_O_LOG_N : COMPLEXITY_O_N;
    if (c.n_power == 1) return c.log_power == 0 ? COMPLEXITY_O_N :
                               c.log_power == 1 ? COMPLEXITY_O_N_LOG_N : COMPLEXITY_O_N_SQUARED;
    int power = c.n_power + (c.log_power > 0 ? 1 : 0);
    return power == 2 ? COMPLEXITY_O_N_SQUARED :
           power == 3 ? COMPLEXITY_O_N_CUBED : COMPLEXITY_O_N_K;
}

static const char *_name(Cost c)
{
    return complexity_class_to_string(_to_class(c));
}

/* =========================================================================
 * C library functions
 * ========================================================================= */

typedef struct {
    const char *name;
    ComplexityClass complexity;
    int size_arg;       /* argument that bounds the work, or -1 */
    int literal_args;   /* a string literal in the first N bounds the work */
} LibraryFunction;

/* printf and friends are left out: their cost follows the format string, which
 * is nearly always short and fixed. */
static const LibraryFunction _library[] = {
    { "strlen", COMPLEXITY_O_N, -1, 1 },   { "strcmp", COMPLEXITY_O_N, -1, 2 },
    { "strcasecmp", COMPLEXITY_O_N, -1, 2 },
    { "strcpy", COMPLEXITY_O_N, -1, 2 },   { "strcat", COMPLEXITY_O_N, -1, 0 },
    { "strncat", COMPLEXITY_O_N, -1, 0 },  { "strncpy", COMPLEXITY_O_N, 2, 0 },
    { "strncmp", COMPLEXITY_O_N, 2, 2 },   { "strchr", COMPLEXITY_O_N, -1, 1 },
    { "strrchr", COMPLEXITY_O_N, -1, 1 },  { "strstr", COMPLEXITY_O_N, -1, 1 },
    { "strspn", COMPLEXITY_O_N, -1, 1 },   { "strcspn", COMPLEXITY_O_N, -1, 1 },
    { "strpbrk", COMPLEXITY_O_N, -1, 1 },  { "strtok", COMPLEXITY_O_N, -1, 0 },
    { "strdup", COMPLEXITY_O_N, -1, 1 },   { "strndup", COMPLEXITY_O_N, 1, 1 },
    { "index", COMPLEXITY_O_N, -1, 1 },    { "rindex", COMPLEXITY_O_N, -1, 1 },
    { "memcpy", COMPLEXITY_O_N, 2, 0 },    { "memmove", COMPLEXITY_O_N, 2, 0 },
    { "memset", COMPLEXITY_O_N, 2, 0 },    { "memcmp", COMPLEXITY_O_N, 2, 0 },
    { "memchr", COMPLEXITY_O_N, 2, 0 },    { "calloc", COMPLEXITY_O_N, 0, 0 },
    { "fgets", COMPLEXITY_O_N, 1, 0 },     { "gets", COMPLEXITY_O_N, -1, 0 },
    { "fread", COMPLEXITY_O_N, 2, 0 },     { "fwrite", COMPLEXITY_O_N, 2, 0 },
    { "atoi", COMPLEXITY_O_N, -1, 1 },     { "atol", COMPLEXITY_O_N, -1, 1 },
    { "atof", COMPLEXITY_O_N, -1, 1 },
    { "bsearch", COMPLEXITY_O_LOG_N, 2, 0 },
    /* The C standard sets no limit for qsort; this is what libraries aim for */
    { "qsort", COMPLEXITY_O_N_LOG_N, 1, 0 },
    { "heapsort", COMPLEXITY_O_N_LOG_N, 1, 0 },
    { "mergesort", COMPLEXITY_O_N_LOG_N, 1, 0 },
};

static const LibraryFunction *_find_library(const char *name)
{
    for (size_t i = 0; name && i < sizeof(_library) / sizeof(_library[0]); i++)
        if (strcmp(name, _library[i].name) == 0) return &_library[i];
    return NULL;
}

ComplexityClass get_known_function_complexity(const char *func_name)
{
    const LibraryFunction *function = _find_library(func_name);
    return function ? function->complexity : COMPLEXITY_UNKNOWN;
}

/* =========================================================================
 * Results
 * ========================================================================= */

static ComplexityResult *_result_create(const CioptNode *func)
{
    ComplexityResult *r = (ComplexityResult *)calloc(1, sizeof(ComplexityResult));
    if (!r) return NULL;
    r->function_name = strdup(func->data.func_def.name);
    if (!r->function_name) { free(r); return NULL; }
    r->lineno = func->lineno;
    r->end_lineno = func->end_lineno;
    r->estimated_complexity = COMPLEXITY_O_1;
    r->confidence = 0.95;
    return r;
}

void complexity_result_free(ComplexityResult *result)
{
    if (!result) return;
    free(result->function_name);
    for (size_t i = 0; i < result->explanations_count; i++) {
        free(result->explanations[i].source);
        free(result->explanations[i].description);
        free(result->explanations[i].detail);
    }
    free(result->explanations);
    for (size_t i = 0; i < result->warnings_count; i++)
        free(result->warnings[i]);
    free(result->warnings);
    free(result);
}

static void _explain(ComplexityResult *r, const char *source, Cost cost, int lineno,
                     const char *fmt, ...)
{
    char text[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    ComplexityExplanation *grown = (ComplexityExplanation *)realloc(
        r->explanations, (r->explanations_count + 1) * sizeof(*grown));
    if (!grown) return;
    r->explanations = grown;
    ComplexityExplanation *e = &grown[r->explanations_count++];
    e->source = strdup(source);
    e->complexity = _to_class(cost);
    e->lineno = lineno;
    e->description = strdup(text);
    e->detail = strdup("");
}

static void _warn(ComplexityResult *r, const char *fmt, ...)
{
    char text[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    char *copy = strdup(text);
    char **grown = copy ? (char **)realloc(r->warnings,
        (r->warnings_count + 1) * sizeof(char *)) : NULL;
    if (!grown) { free(copy); return; }
    r->warnings = grown;
    grown[r->warnings_count++] = copy;
}

static void _limit_confidence(ComplexityResult *r, double limit)
{
    if (r->confidence > limit) r->confidence = limit;
}

/* =========================================================================
 * Variable definitions
 *
 * Every place in a function where a variable gets a value, sorted by name and
 * then by position, so "how does i change inside this loop" is a quick lookup.
 * ========================================================================= */

typedef enum {
    DEF_SET,            /* any other new value */
    DEF_UP,             /* ++, += */
    DEF_DOWN,           /* --, -= */
    DEF_GROW,           /* *=, <<= : multiplied */
    DEF_SHRINK,         /* /=, >>=, x &= x - 1 : divided, or one bit fewer */
    DEF_ESCAPE          /* &x : may change anywhere */
} DefKind;

typedef struct {
    const char *name;
    CioptNode *value;   /* the new value or the step; may be NULL */
    DefKind kind;
    bool declares;
    unsigned order;
    unsigned guard;     /* innermost if, switch or loop around it */
} Def;

typedef struct {
    CioptNode *node;    /* the function definition */
    ComplexityResult *result;
    Cost cost;
    size_t *callees;
    size_t callees_count;
    size_t callees_capacity;
    size_t component;   /* functions that call each other share a number */
} Function;

typedef struct ConstantLoop {
    CioptNode *loop;
    const struct ConstantLoop *outer;
} ConstantLoop;

typedef struct {
    Function *functions;
    size_t functions_count;
    HashMap *index;     /* name to index + 1 */

    Function *current;
    Def *defs;
    size_t defs_count;
    size_t defs_capacity;
    unsigned next_order;
    unsigned guard;
    const ConstantLoop *constant_loops;     /* those around the current node */
    int loop_depth;
    bool out_of_memory;
} Model;

static const char *_identifier(const CioptNode *node)
{
    return node && node->type == CIOPT_NODE_IDENTIFIER ? node->data.identifier.name : NULL;
}

static bool _is_op(const char *op, const char *a, const char *b)
{
    return op && (strcmp(op, a) == 0 || strcmp(op, b) == 0);
}

static bool _names_match(CioptNode *node, void *ctx)
{
    const char *name = _identifier(node);
    return name && strcmp(name, (const char *)ctx) == 0;
}

static bool _mentions(CioptNode *expr, const char *name)
{
    return name && ciopt_any_node(expr, _names_match, (void *)name);
}

static void _add_def(Model *m, const char *name, CioptNode *value, DefKind kind,
                     bool declares, unsigned order)
{
    if (!name) return;
    if (m->defs_count == m->defs_capacity) {
        size_t capacity = m->defs_capacity ? m->defs_capacity * 2 : 64;
        Def *grown = (Def *)realloc(m->defs, capacity * sizeof(Def));
        if (!grown) { m->out_of_memory = true; return; }
        m->defs = grown;
        m->defs_capacity = capacity;
    }
    m->defs[m->defs_count++] = (Def){ name, value, kind, declares, order, m->guard };
}

static bool _is_bit_and(CioptNode *node, void *ctx)
{
    (void)ctx;
    return node->type == CIOPT_NODE_BINARY_OP && _is_op(node->data.binary_op.op, "&", "&");
}

/* Kind of `x op= value`; op is the operator without the "=". */
static DefKind _step_kind(const char *name, const char *op, CioptNode *value)
{
    if (_is_op(op, "+", "-")) {
        bool up = op[0] == '+';
        /* x += x doubles; x += x & -x moves by the lowest set bit */
        if (_mentions(value, name)) {
            if (_identifier(value)) return up ? DEF_GROW : DEF_SET;
            return ciopt_any_node(value, _is_bit_and, NULL) ? (up ? DEF_GROW : DEF_SHRINK) : DEF_SET;
        }
        return up ? DEF_UP : DEF_DOWN;
    }
    bool literal = value && (value->type == CIOPT_NODE_INT_LITERAL ||
                             value->type == CIOPT_NODE_FLOAT_LITERAL ||
                             value->type == CIOPT_NODE_IDENTIFIER);
    if (literal && !_mentions(value, name)) {
        if (_is_op(op, "*", "<<")) return DEF_GROW;
        if (_is_op(op, "/", ">>")) return DEF_SHRINK;
    }
    if (_is_op(op, "&", "&") && _mentions(value, name)) return DEF_SHRINK;
    return DEF_SET;
}

static void _collect_defs(CioptNode *node, void *ctx)
{
    Model *m = (Model *)ctx;
    node->order = m->next_order++;

    if (node->type == CIOPT_NODE_VARIABLE_DECL) {
        _add_def(m, node->data.var_decl.name, node->data.var_decl.init, DEF_SET, true, node->order);
    } else if (node->type == CIOPT_NODE_ASSIGNMENT) {
        const char *name = _identifier(node->data.assignment.target);
        const char *op = node->data.assignment.op;
        CioptNode *value = node->data.assignment.value;
        if (name && op) {
            size_t op_len = strlen(op);
            char step[4] = "";
            CioptNode *amount = value;
            if (op_len > 1 && op_len <= sizeof(step)) {
                memcpy(step, op, op_len - 1);
            } else if (value && value->type == CIOPT_NODE_BINARY_OP && value->data.binary_op.op) {
                /* x = x + 1 means the same as x += 1 */
                CioptNode *left = value->data.binary_op.left, *right = value->data.binary_op.right;
                const char *inner = value->data.binary_op.op;
                bool swaps = _is_op(inner, "+", "*");
                if (strlen(inner) < sizeof(step) &&
                    (_names_match(left, (void *)name) || (swaps && right && _names_match(right, (void *)name)))) {
                    strcpy(step, inner);
                    amount = _names_match(left, (void *)name) ? right : left;
                }
            }
            DefKind kind = step[0] ? _step_kind(name, step, amount) : DEF_SET;
            _add_def(m, name, kind == DEF_SET ? value : amount, kind, false, node->order);
        }
    } else if (node->type == CIOPT_NODE_UNARY_OP) {
        const char *name = _identifier(node->data.unary_op.operand);
        const char *op = node->data.unary_op.op;
        if (_is_op(op, "++", "--"))
            _add_def(m, name, NULL, op[0] == '+' ? DEF_UP : DEF_DOWN, false, node->order);
        else if (_is_op(op, "&", "&"))
            _add_def(m, name, NULL, DEF_ESCAPE, false, node->order);
    }

    unsigned outer = m->guard;
    if (ciopt_node_is_loop(node->type) || node->type == CIOPT_NODE_IF ||
        node->type == CIOPT_NODE_SWITCH || node->type == CIOPT_NODE_TERNARY ||
        (node->type == CIOPT_NODE_BINARY_OP && _is_op(node->data.binary_op.op, "&&", "||")))
        m->guard = node->order;
    ciopt_node_visit_children(node, _collect_defs, m);
    m->guard = outer;
    node->order_end = m->next_order;
}

static int _compare_defs(const void *a, const void *b)
{
    const Def *x = (const Def *)a, *y = (const Def *)b;
    int by_name = strcmp(x->name, y->name);
    if (by_name) return by_name;
    return x->order < y->order ? -1 : x->order > y->order;
}

/* All definitions of a name, as a range in m->defs. */
static const Def *_defs_of(const Model *m, const char *name, size_t *count)
{
    *count = 0;
    if (!name) return NULL;
    size_t low = 0, high = m->defs_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (strcmp(m->defs[middle].name, name) < 0) low = middle + 1;
        else high = middle;
    }
    while (low + *count < m->defs_count && strcmp(m->defs[low + *count].name, name) == 0)
        (*count)++;
    return *count ? &m->defs[low] : NULL;
}

static bool _within(const CioptNode *node, unsigned order)
{
    return node && order >= node->order && order < node->order_end;
}

/* Inside the part of a loop that repeats, which excludes the for initializer. */
static bool _repeats_in(const CioptNode *loop, unsigned order)
{
    return _within(loop, order) &&
           !(loop->type == CIOPT_NODE_FOR && _within(loop->data.for_loop.init, order));
}

/* =========================================================================
 * Constant expressions
 * ========================================================================= */

static bool _is_fixed(const Model *m, CioptNode *expr, int depth);

/* A local that only ever holds constants, or that counts a constant loop. */
static bool _is_fixed_variable(const Model *m, const char *name, int depth)
{
    for (const ConstantLoop *l = m->constant_loops; l; l = l->outer)
        if (_mentions(ciopt_loop_condition(l->loop), name)) return true;
    if (depth <= 0) return false;
    size_t count;
    const Def *defs = _defs_of(m, name, &count);
    bool declared = false;
    for (size_t i = 0; i < count; i++) {
        if (defs[i].declares) declared = true;
        if (defs[i].declares && !defs[i].value) continue;
        if (defs[i].kind != DEF_SET || !_is_fixed(m, defs[i].value, depth - 1)) return false;
    }
    return declared;
}

static bool _is_fixed(const Model *m, CioptNode *expr, int depth)
{
    if (!expr) return false;
    switch (expr->type) {
        case CIOPT_NODE_INT_LITERAL:
        case CIOPT_NODE_FLOAT_LITERAL:
        case CIOPT_NODE_CHAR_LITERAL:
        case CIOPT_NODE_SIZEOF:
            return true;
        case CIOPT_NODE_CAST:
            return _is_fixed(m, expr->data.cast.expr, depth);
        case CIOPT_NODE_UNARY_OP:
            return !_is_op(expr->data.unary_op.op, "*", "&") &&
                   !_is_op(expr->data.unary_op.op, "++", "--") &&
                   _is_fixed(m, expr->data.unary_op.operand, depth);
        case CIOPT_NODE_BINARY_OP:
            return _is_fixed(m, expr->data.binary_op.left, depth) &&
                   _is_fixed(m, expr->data.binary_op.right, depth);
        case CIOPT_NODE_TERNARY:
            return _is_fixed(m, expr->data.ternary.then_expr, depth) &&
                   _is_fixed(m, expr->data.ternary.else_expr, depth);
        case CIOPT_NODE_IDENTIFIER:
            return _is_fixed_variable(m, expr->data.identifier.name, depth);
        default:
            return false;
    }
}

#define FIXED_DEPTH 3

/* Starts at a constant and is then only stepped by the loop. */
static bool _counts_from_constant(const Model *m, const char *name, const CioptNode *loop)
{
    size_t count;
    const Def *defs = _defs_of(m, name, &count);
    const CioptNode *init = loop->type == CIOPT_NODE_FOR ? loop->data.for_loop.init : NULL;
    bool set_in_init = false, starts = false, steps = false;
    for (size_t i = 0; i < count; i++)
        if (_within(init, defs[i].order) && defs[i].value) set_in_init = true;
    for (size_t i = 0; i < count; i++) {
        const Def *def = &defs[i];
        if (_repeats_in(loop, def->order)) {
            if (def->kind == DEF_SET || def->kind == DEF_ESCAPE) return false;
            steps = true;
        } else if (_within(init, def->order) || !set_in_init) {
            if (def->declares && !def->value) continue;
            if (def->kind != DEF_SET || !_is_fixed(m, def->value, FIXED_DEPTH)) return false;
            starts = true;
        }
    }
    return starts && steps;
}

typedef struct {
    const Model *m;
    const CioptNode *loop;
    bool counts;
} BoundCheck;

/* True for anything in a comparison that could depend on the input. */
static bool _depends_on_input(CioptNode *node, void *ctx)
{
    BoundCheck *check = (BoundCheck *)ctx;
    switch (node->type) {
        case CIOPT_NODE_CALL:
        case CIOPT_NODE_SUBSCRIPT:
        case CIOPT_NODE_MEMBER_ACCESS:
        case CIOPT_NODE_ASSIGNMENT:
        case CIOPT_NODE_STRING_LITERAL:
            return true;
        case CIOPT_NODE_UNARY_OP:
            return _is_op(node->data.unary_op.op, "*", "&");
        case CIOPT_NODE_IDENTIFIER:
            if (_counts_from_constant(check->m, node->data.identifier.name, check->loop)) {
                check->counts = true;
                return false;
            }
            return !_is_fixed_variable(check->m, node->data.identifier.name, FIXED_DEPTH);
        default:
            return false;
    }
}

static bool _has_constant_bound(const Model *m, CioptNode *condition, const CioptNode *loop)
{
    if (!condition) return false;
    if (condition->type == CIOPT_NODE_BINARY_OP) {
        const char *op = condition->data.binary_op.op;
        CioptNode *left = condition->data.binary_op.left, *right = condition->data.binary_op.right;
        /* Either half of && ends the loop; both halves of || have to */
        if (_is_op(op, "&&", "&&"))
            return _has_constant_bound(m, left, loop) || _has_constant_bound(m, right, loop);
        if (_is_op(op, "||", "||"))
            return _has_constant_bound(m, left, loop) && _has_constant_bound(m, right, loop);
    }
    BoundCheck check = { m, loop, false };
    return !ciopt_any_node(condition, _depends_on_input, &check) && check.counts;
}

/* =========================================================================
 * Halving and doubling
 * ========================================================================= */

enum { SCALE_DOWN = 1, SCALE_UP = 2 };

typedef struct {
    const Model *m;
    const CioptNode *scope;     /* where helper variables are looked up */
    CioptNode *related;         /* the scaled value must use one of its names */
    const char *skip;
    int depth;
    int scale;
} ScaleSearch;

static bool _shares_name(CioptNode *node, void *ctx)
{
    return _identifier(node) && _mentions((CioptNode *)ctx, _identifier(node));
}

static bool _is_factor(const CioptNode *node)
{
    return node && ((node->type == CIOPT_NODE_INT_LITERAL && node->data.int_literal.value > 1) ||
                    (node->type == CIOPT_NODE_FLOAT_LITERAL && node->data.float_literal.value > 1.0));
}

/* Looks for x / 2, x >> 1, a % b, x * 2 or x << 1 in the arithmetic that makes
 * up a value, following helper variables such as mid. Array elements and call
 * results are data, not arithmetic on the loop's own variables. */
static void _find_scale(CioptNode *node, void *ctx)
{
    ScaleSearch *s = (ScaleSearch *)ctx;
    if (node->type == CIOPT_NODE_SUBSCRIPT || node->type == CIOPT_NODE_CALL ||
        node->type == CIOPT_NODE_MEMBER_ACCESS)
        return;
    if (node->type == CIOPT_NODE_BINARY_OP) {
        const char *op = node->data.binary_op.op;
        CioptNode *left = node->data.binary_op.left, *right = node->data.binary_op.right;
        bool left_related = ciopt_any_node(left, _shares_name, s->related);
        bool shift = right && right->type == CIOPT_NODE_INT_LITERAL && right->data.int_literal.value > 0;
        if (left_related && ((_is_op(op, "/", "/") && _is_factor(right)) || (_is_op(op, ">>", ">>") && shift)))
            s->scale |= SCALE_DOWN;
        if (_is_op(op, "%", "%") && _identifier(right) && _mentions(s->related, _identifier(right)))
            s->scale |= SCALE_DOWN;
        if ((left_related && ((_is_op(op, "*", "*") && _is_factor(right)) || (_is_op(op, "<<", "<<") && shift))) ||
            (_is_op(op, "*", "*") && _is_factor(left) && ciopt_any_node(right, _shares_name, s->related)))
            s->scale |= SCALE_UP;
    }
    const char *name = _identifier(node);
    if (name && s->depth > 0 && !(s->skip && strcmp(name, s->skip) == 0)) {
        size_t count;
        const Def *defs = _defs_of(s->m, name, &count);
        s->depth--;
        for (size_t i = 0; i < count; i++)
            if (defs[i].kind == DEF_SET && defs[i].value && _within(s->scope, defs[i].order))
                _find_scale(defs[i].value, s);
        s->depth++;
    }
    ciopt_node_visit_children(node, _find_scale, s);
}

static int _scale_of(const Model *m, CioptNode *value, const CioptNode *scope,
                     CioptNode *related, const char *skip)
{
    ScaleSearch search = { m, scope, related, skip, 3, 0 };
    if (value) _find_scale(value, &search);
    return search.scale;
}

/* =========================================================================
 * How often does a loop run?
 * ========================================================================= */

typedef struct {
    const Model *m;
    const CioptNode *loop;
    CioptNode *condition;
    int changes;            /* definitions of condition variables in the loop */
    int scaled;             /* how many of them multiply or divide */
    bool always_scaled;     /* one of them runs on every pass */
    bool unpredictable;     /* one variable both grows and shrinks */
} Progress;

static void _measure_progress(CioptNode *node, void *ctx)
{
    Progress *p = (Progress *)ctx;
    const char *name = _identifier(node);
    size_t count;
    const Def *defs = _defs_of(p->m, name, &count);
    int directions = 0;
    for (size_t i = 0; i < count; i++) {
        const Def *def = &defs[i];
        if (!_repeats_in(p->loop, def->order)) continue;
        int scale = def->kind == DEF_GROW ? SCALE_UP : def->kind == DEF_SHRINK ? SCALE_DOWN :
                    def->kind == DEF_SET ? _scale_of(p->m, def->value, p->loop, p->condition, name) : 0;
        p->changes++;
        if (scale) {
            p->scaled++;
            if (def->guard == p->loop->order) p->always_scaled = true;
        }
        directions |= scale;
    }
    if (directions == (SCALE_UP | SCALE_DOWN)) p->unpredictable = true;
    ciopt_node_visit_children(node, _measure_progress, p);
}

/* The condition of the first `if (...) break;` directly in a loop body. */
static void _find_exit_condition(CioptNode *node, void *ctx)
{
    CioptNode **found = (CioptNode **)ctx;
    if (*found || ciopt_node_is_loop(node->type) || node->type == CIOPT_NODE_SWITCH) return;
    if (node->type == CIOPT_NODE_IF && ciopt_always_leaves_loop(node->data.if_stmt.then_body))
        *found = node->data.if_stmt.condition;
    else
        ciopt_node_visit_children(node, _find_exit_condition, found);
}

/* Could this node change what the condition reads, other than by a plain
 * assignment to one of its variables? */
static bool _may_change(CioptNode *node, void *ctx)
{
    if (node->type == CIOPT_NODE_CALL) return true;
    CioptNode *target = node->type == CIOPT_NODE_ASSIGNMENT ? node->data.assignment.target :
        node->type == CIOPT_NODE_UNARY_OP && _is_op(node->data.unary_op.op, "++", "--")
            ? node->data.unary_op.operand : NULL;
    return target && ciopt_any_node(target, _shares_name, ctx);
}

/* A name from outside the function: a global, or a macro for a register. */
static bool _is_outside_name(const Model *m, const CioptNode *node)
{
    const char *name = _identifier(node);
    if (!name || strcmp(name, "NULL") == 0 || _mentions(m->current->node->data.func_def.params, name))
        return false;
    size_t count;
    const Def *defs = _defs_of(m, name, &count);
    for (size_t i = 0; i < count; i++)
        if (defs[i].declares) return false;
    return true;
}

/* Anything that makes progress, as opposed to looking again: a step, a call
 * that is given something to work on, or a value built from an earlier one. */
static bool _makes_progress(CioptNode *node, void *ctx)
{
    const Progress *p = (const Progress *)ctx;
    if (node->type == CIOPT_NODE_CALL) return node->data.call.args.count > 0;
    if (node->type == CIOPT_NODE_UNARY_OP) return _is_op(node->data.unary_op.op, "++", "--");
    CioptNode *value = NULL, *target = NULL;
    if (node->type == CIOPT_NODE_VARIABLE_DECL) value = node->data.var_decl.init;
    else if (node->type == CIOPT_NODE_ASSIGNMENT) {
        value = node->data.assignment.value;
        target = node->data.assignment.target;
        /* Setting or clearing register bits is not counting */
        if (_is_op(node->data.assignment.op, "|=", "&=") && _is_outside_name(p->m, target)) return false;
        if (_identifier(target) && !_is_op(node->data.assignment.op, "=", "=")) return true;
        if (value && target && ciopt_any_node(value, _shares_name, target)) return true;
    }
    if (value && value->type == CIOPT_NODE_MEMBER_ACCESS) {
        /* p = q->next moves along a list if q changes too */
        size_t count;
        const Def *defs = _defs_of(p->m, _identifier(value->data.member_access.object), &count);
        for (size_t i = 0; i < count; i++)
            if (_repeats_in(p->loop, defs[i].order)) return true;
    }
    return false;
}

static bool _reads_memory(CioptNode *node, void *ctx)
{
    return _is_outside_name((const Model *)ctx, node) || node->type == CIOPT_NODE_MEMBER_ACCESS ||
           (node->type == CIOPT_NODE_UNARY_OP && _is_op(node->data.unary_op.op, "*", "*"));
}

/* `while (!(UART->SR & READY)) if (now() - start > LIMIT) return -1;` */
static bool _is_polling(const Model *m, CioptNode *loop)
{
    Progress p = { .m = m, .loop = loop };
    CioptNode *condition = ciopt_loop_condition(loop), *body = ciopt_loop_body(loop);
    if (loop->type == CIOPT_NODE_FOR && loop->data.for_loop.update) return false;
    return (ciopt_any_node(condition, _reads_memory, (void *)m) || ciopt_any_node(body, _reads_memory, (void *)m)) &&
           !ciopt_any_node(condition, _makes_progress, &p) && !ciopt_any_node(body, _makes_progress, &p);
}

typedef struct {
    Cost passes;
    double confidence;
    const char *note;       /* why the count is special, or NULL */
} Passes;

/* `for (j = i; j < n; j += i)` inside a loop over i: n/1 + n/2 + n/3 + ...
 * adds up to n log n, so each inner loop averages log n passes. */
static bool _steps_by_outer_counter(const Model *m, const CioptNode *loop, const CioptNode *outer)
{
    CioptNode *update = loop->type == CIOPT_NODE_FOR ? loop->data.for_loop.update : NULL;
    if (!outer || !update || update->type != CIOPT_NODE_ASSIGNMENT ||
        !_is_op(update->data.assignment.op, "+=", "+="))
        return false;
    const char *step = _identifier(update->data.assignment.value);
    size_t count;
    const Def *defs = _defs_of(m, step, &count);
    bool counted = false;
    for (size_t i = 0; i < count; i++) {
        if (!_repeats_in(outer, defs[i].order)) continue;
        if (defs[i].kind != DEF_UP || defs[i].value || _within(loop, defs[i].order)) return false;
        counted = true;
    }
    return counted && _mentions(ciopt_loop_condition(outer), step);
}

static Passes _count_passes(const Model *m, CioptNode *loop, const CioptNode *outer)
{
    CioptNode *condition = ciopt_loop_condition(loop);
    CioptNode *body = ciopt_loop_body(loop);

    if (condition && condition->type == CIOPT_NODE_INT_LITERAL && condition->data.int_literal.value == 0)
        return (Passes){ COST_1, 0.95, NULL };
    if (ciopt_always_leaves_loop(body))
        return (Passes){ COST_1, 0.95, NULL };
    if (ciopt_loop_is_endless(loop))
        return (Passes){ COST_1, 0.6, "runs forever, so the cost shown is for one pass" };
    if (_is_polling(m, loop))
        return (Passes){ COST_1, 0.6, "waits for something outside the loop; waiting time is not counted" };
    if (!condition || condition->type == CIOPT_NODE_INT_LITERAL) {
        condition = NULL;
        if (body) _find_exit_condition(body, &condition);
        if (!condition)
            return (Passes){ COST_N, 0.5, "has no exit condition that could be analyzed" };
    }

    if (_has_constant_bound(m, condition, loop)) return (Passes){ COST_1, 0.95, NULL };

    Progress p = { .m = m, .loop = loop, .condition = condition };
    _measure_progress(condition, &p);
    if (p.unpredictable)
        return (Passes){ COST_UNKNOWN, 0.2, "both grows and shrinks its variable, so the number of passes cannot be predicted" };
    if (p.always_scaled || (p.changes > 0 && p.scaled == p.changes))
        return (Passes){ COST_LOG_N, 0.85, NULL };
    if (p.changes == 0 && !ciopt_any_node(loop, _may_change, condition))
        return (Passes){ COST_1, 0.5, "waits for something outside the loop; waiting time is not counted" };
    if (_steps_by_outer_counter(m, loop, outer)) return (Passes){ COST_LOG_N, 0.7, NULL };
    return (Passes){ COST_N, p.changes > 0 ? 0.85 : 0.6, NULL };
}

/* An inner loop that carries on where it stopped on the previous pass of the
 * outer loop, as in a sliding window, runs n times in total and not n times
 * per pass. True if its variables only ever move one way in the outer loop. */
typedef struct {
    const Model *m;
    const CioptNode *loop;
    const CioptNode *outer;
    bool moves;
    bool both_ways;     /* a variable goes up and down, but never restarts */
} CarryOn;

static bool _starts_over(CioptNode *node, void *ctx)
{
    CarryOn *c = (CarryOn *)ctx;
    if (node->type == CIOPT_NODE_CALL) return true;
    const char *name = _identifier(node);
    size_t count;
    const Def *defs = _defs_of(c->m, name, &count);
    bool up = false, down = false, moves = false, set = false;
    for (size_t i = 0; i < count; i++) {
        if (!_repeats_in(c->outer, defs[i].order)) continue;
        const CioptNode *value = defs[i].value;
        bool advances = defs[i].kind == DEF_SET && value && !defs[i].declares &&
                        value->type == CIOPT_NODE_MEMBER_ACCESS &&
                        _mentions(value->data.member_access.object, name);   /* p = p->next */
        if (defs[i].kind == DEF_UP || advances) up = true;
        else if (defs[i].kind == DEF_DOWN) down = true;
        else set = true;
        if (_repeats_in(c->loop, defs[i].order)) moves = true;
    }
    if (!moves) return false;       /* a limit; it may be anything */
    c->moves = true;
    if (up && down) c->both_ways = true;
    return set;
}

/* Reads a[i] where every pass moves i on and nothing in the outer loop moves
 * it back: there cannot be more passes than the array has elements. */
static bool _reads_onward(CioptNode *node, void *ctx)
{
    const CarryOn *c = (const CarryOn *)ctx;
    const char *name = node->type == CIOPT_NODE_SUBSCRIPT ? _identifier(node->data.subscript.index) : NULL;
    size_t count;
    const Def *defs = _defs_of(c->m, name, &count);
    bool every_pass = false;
    for (size_t i = 0; i < count; i++) {
        if (!_repeats_in(c->outer, defs[i].order)) continue;
        if (defs[i].kind != DEF_UP) return false;
        if (_repeats_in(c->loop, defs[i].order) && defs[i].guard == c->loop->order) every_pass = true;
    }
    return every_pass;
}

static bool _carries_on(const Model *m, CioptNode *loop, const CioptNode *outer)
{
    CarryOn c = { m, loop, outer, false, false };
    CioptNode *condition = ciopt_loop_condition(loop);
    if (!outer || !condition || ciopt_any_node(condition, _starts_over, &c) || !c.moves) return false;
    return !c.both_ways || ciopt_any_node(ciopt_loop_body(loop), _reads_onward, &c);
}

/* =========================================================================
 * Cost of code
 * ========================================================================= */

static Function *_find_function(const Model *m, const char *name)
{
    size_t index = name ? (size_t)(uintptr_t)hashmap_get(m->index, name) : 0;
    return index ? &m->functions[index - 1] : NULL;
}

static bool _is_recursive_call(const Model *m, const CioptNode *node)
{
    if (node->type != CIOPT_NODE_CALL) return false;
    const Function *callee = _find_function(m, node->data.call.name);
    return callee && callee->component == m->current->component;
}

static Cost _library_cost(const Model *m, const CioptNode *call)
{
    const LibraryFunction *f = _find_library(call->data.call.name);
    if (!f) return COST_1;
    const CioptNodeList *args = &call->data.call.args;
    if (f->size_arg >= 0 && (size_t)f->size_arg < args->count &&
        _is_fixed(m, args->nodes[f->size_arg], FIXED_DEPTH))
        return COST_1;
    for (size_t i = 0; i < args->count && i < (size_t)f->literal_args; i++)
        if (args->nodes[i]->type == CIOPT_NODE_STRING_LITERAL) return COST_1;
    return f->complexity == COMPLEXITY_O_LOG_N ? COST_LOG_N :
           f->complexity == COMPLEXITY_O_N_LOG_N ? COST_N_LOG_N : COST_N;
}

typedef struct {
    Model *m;
    const CioptNode *loop;  /* nearest enclosing loop */
    Cost total;
    Cost *carried;          /* cost to add once to the enclosing loop */
} CostVisit;

static Cost _cost(Model *m, CioptNode *node, const CioptNode *loop, Cost *carried);

static void _add_child_cost(CioptNode *child, void *ctx)
{
    CostVisit *v = (CostVisit *)ctx;
    v->total = _max(v->total, _cost(v->m, child, v->loop, v->carried));
}

static Cost _children_cost(Model *m, CioptNode *node, const CioptNode *loop, Cost *carried)
{
    CostVisit visit = { m, loop, COST_1, carried };
    ciopt_node_visit_children(node, _add_child_cost, &visit);
    return visit.total;
}

static Cost _loop_cost(Model *m, CioptNode *node, const CioptNode *outer, Cost *carried)
{
    ComplexityResult *r = m->current->result;
    CioptNode *init = node->type == CIOPT_NODE_FOR ? node->data.for_loop.init : NULL;
    Cost before = init ? _cost(m, init, outer, carried) : COST_1;

    Passes count = _count_passes(m, node, outer);
    _limit_confidence(r, count.confidence);
    node->constant_loop = _is_constant(count.passes) && !count.note;

    ConstantLoop constant = { node, m->constant_loops };
    if (node->constant_loop) m->constant_loops = &constant;
    m->loop_depth++;
    Cost once = COST_1;
    CioptNode *parts[] = { ciopt_loop_condition(node), ciopt_loop_body(node),
                           node->type == CIOPT_NODE_FOR ? node->data.for_loop.update : NULL };
    Cost pass = COST_1;
    for (size_t i = 0; i < 3; i++)
        if (parts[i]) pass = _max(pass, _cost(m, parts[i], node, &once));
    m->loop_depth--;
    m->constant_loops = constant.outer;

    Cost total = _max(_times(count.passes, pass), once);
    if (m->loop_depth == 0 || count.note) {
        const char *kind = node->type == CIOPT_NODE_FOR ? "For" :
                           node->type == CIOPT_NODE_WHILE ? "While" : "Do-while";
        if (count.note)
            _explain(r, "loop", total, node->lineno, "%s loop at line %d %s", kind, node->lineno, count.note);
        else
            _explain(r, "loop", total, node->lineno, "%s loop at line %d: %s passes, %s in total",
                     kind, node->lineno, _name(count.passes), _name(total));
    }
    if (outer && carried && !_is_constant(count.passes) && _carries_on(m, node, outer)) {
        *carried = _max(*carried, total);
        return before;
    }
    return _max(before, total);
}

static Cost _cost(Model *m, CioptNode *node, const CioptNode *loop, Cost *carried)
{
    if (!node) return COST_1;
    ComplexityResult *r = m->current->result;

    if (ciopt_node_is_loop(node->type)) return _loop_cost(m, node, loop, carried);

    if (node->type == CIOPT_NODE_BLOCK) {
        Cost total = COST_1;
        bool reachable = true;
        for (size_t i = 0; i < node->data.block.stmts.count; i++) {
            CioptNode *stmt = node->data.block.stmts.nodes[i];
            if (!reachable && ciopt_has_entry_point(stmt)) reachable = true;
            if (!reachable) continue;
            total = _max(total, _cost(m, stmt, loop, carried));
            if (ciopt_never_continues(stmt)) reachable = false;
        }
        return total;
    }
    if (node->type == CIOPT_NODE_IF && node->data.if_stmt.condition &&
        node->data.if_stmt.condition->type == CIOPT_NODE_INT_LITERAL &&
        node->data.if_stmt.condition->data.int_literal.value == 0 &&
        !ciopt_has_entry_point(node->data.if_stmt.then_body))
        return _cost(m, node->data.if_stmt.else_body, loop, carried);

    Cost total = _children_cost(m, node, loop, carried);
    if (node->type == CIOPT_NODE_CALL && !_is_recursive_call(m, node)) {
        const char *name = node->data.call.name ? node->data.call.name : "";
        const Function *callee = _find_function(m, name);
        Cost call = callee ? callee->cost : _library_cost(m, node);
        if (callee && callee->result) _limit_confidence(r, callee->result->confidence);
        else if (!_find_library(name)) _limit_confidence(r, 0.9);   /* assumed O(1) */
        if (!_is_constant(call))
            _explain(r, "call", call, node->lineno, "%.80s() call: %s", name, _name(call));
        total = _max(total, call);
    }
    return total;
}

/* =========================================================================
 * Recursion
 * ========================================================================= */

/* Fewest and most recursive calls made by code that then falls through to the
 * next statement, and by code that leaves the function or loop. */
typedef struct {
    bool falls, leaves;
    int fall_min, fall_max;
    int leave_min, leave_max;
} Paths;

#define MANY_CALLS 1000

static int _smaller(int a, int b) { return a < b ? a : b; }
static int _larger(int a, int b) { return a > b ? a : b; }

static Paths _paths(const Model *m, CioptNode *node);

static Paths _then(Paths first, Paths second)
{
    if (!first.falls) return first;
    Paths r = first;
    if (second.leaves) {
        int low = first.fall_min + second.leave_min, high = first.fall_max + second.leave_max;
        r.leave_min = first.leaves ? _smaller(first.leave_min, low) : low;
        r.leave_max = first.leaves ? _larger(first.leave_max, high) : high;
        r.leaves = true;
    }
    r.falls = second.falls;
    r.fall_min = _smaller(first.fall_min + second.fall_min, MANY_CALLS);
    r.fall_max = _smaller(first.fall_max + second.fall_max, MANY_CALLS);
    return r;
}

static Paths _either(Paths a, Paths b)
{
    Paths r = a;
    if (b.falls) {
        r.fall_min = a.falls ? _smaller(a.fall_min, b.fall_min) : b.fall_min;
        r.fall_max = a.falls ? _larger(a.fall_max, b.fall_max) : b.fall_max;
        r.falls = true;
    }
    if (b.leaves) {
        r.leave_min = a.leaves ? _smaller(a.leave_min, b.leave_min) : b.leave_min;
        r.leave_max = a.leaves ? _larger(a.leave_max, b.leave_max) : b.leave_max;
        r.leaves = true;
    }
    return r;
}

typedef struct {
    const Model *m;
    Paths paths;
} PathVisit;

static void _add_paths(CioptNode *child, void *ctx)
{
    PathVisit *v = (PathVisit *)ctx;
    v->paths = _then(v->paths, _paths(v->m, child));
}

static Paths _paths(const Model *m, CioptNode *node)
{
    const Paths nothing = { .falls = true };
    if (!node) return nothing;
    PathVisit v = { m, nothing };

    switch (node->type) {
        case CIOPT_NODE_IF:
            return _then(_paths(m, node->data.if_stmt.condition),
                         _either(_paths(m, node->data.if_stmt.then_body),
                                 _paths(m, node->data.if_stmt.else_body)));
        case CIOPT_NODE_TERNARY:
            return _then(_paths(m, node->data.ternary.condition),
                         _either(_paths(m, node->data.ternary.then_expr),
                                 _paths(m, node->data.ternary.else_expr)));
        case CIOPT_NODE_BINARY_OP:
            if (_is_op(node->data.binary_op.op, "&&", "||"))
                return _then(_paths(m, node->data.binary_op.left),
                             _either(nothing, _paths(m, node->data.binary_op.right)));
            break;
        case CIOPT_NODE_SWITCH: {
            Paths any = nothing;    /* no case matched */
            CioptNode *body = node->data.switch_stmt.body;
            for (size_t i = 0; body && body->type == CIOPT_NODE_BLOCK &&
                               i < body->data.block.stmts.count; i++)
                any = _either(any, _paths(m, body->data.block.stmts.nodes[i]));
            return _then(_paths(m, node->data.switch_stmt.value), any);
        }
        case CIOPT_NODE_FOR:
        case CIOPT_NODE_WHILE:
        case CIOPT_NODE_DO_WHILE: {
            ciopt_node_visit_children(node, _add_paths, &v);
            Paths r = _either(nothing, v.paths);
            /* A few passes still mean several calls */
            if (!ciopt_always_leaves_loop(ciopt_loop_body(node)))
                r.fall_max = _smaller(r.fall_max * 2, MANY_CALLS);
            return r;
        }
        default:
            break;
    }

    ciopt_node_visit_children(node, _add_paths, &v);
    if (_is_recursive_call(m, node)) {
        v.paths.fall_min++;
        v.paths.fall_max++;
    }
    if (ciopt_node_is_jump(node->type)) {
        Paths left = { .leaves = true, .leave_min = v.paths.fall_min, .leave_max = v.paths.fall_max };
        return left;
    }
    return v.paths;
}

typedef struct {
    Model *m;
    CioptNode *params;          /* PARAM_LIST of the current function */
    CioptNode *calls[2];
    int calls_count;
    int repeating_loops;        /* loops around the node whose count grows with n */
    bool in_loop;
    bool divides, steps, follows_links;
    bool unclear;               /* some argument changes in a way not recognized */
    bool repeats_arguments;     /* f(n - 1) and f(n - 2) with all else equal */
} RecursionShape;

typedef struct { const char *name; } ConditionUse;

static bool _is_condition_using(CioptNode *node, void *ctx)
{
    const char *name = ((ConditionUse *)ctx)->name;
    CioptNode *condition = node->type == CIOPT_NODE_IF ? node->data.if_stmt.condition :
        node->type == CIOPT_NODE_TERNARY ? node->data.ternary.condition :
        node->type == CIOPT_NODE_SWITCH ? node->data.switch_stmt.value :
        ciopt_node_is_loop(node->type) ? ciopt_loop_condition(node) : NULL;
    if (node->type == CIOPT_NODE_BINARY_OP && _is_op(node->data.binary_op.op, "&&", "||"))
        condition = node;
    return _mentions(condition, name);
}

typedef struct {
    const Model *m;
    const char *param;          /* NULL: any parameter */
    CioptNode *params;
    int depth;
} LinkSearch;

/* p->next, or a local that was set from it. The argument has the type of the
 * parameter, so this must be one more node of a list or tree. */
static bool _is_link_from(CioptNode *node, void *ctx)
{
    LinkSearch *s = (LinkSearch *)ctx;
    if (node->type == CIOPT_NODE_BINARY_OP) return false;   /* a number */
    if (node->type == CIOPT_NODE_MEMBER_ACCESS) {
        CioptNode *object = node->data.member_access.object;
        if (s->param ? _mentions(object, s->param)
                     : ciopt_any_node(object, _shares_name, s->params)) return true;
    }
    const char *name = _identifier(node);
    if (!name || s->depth <= 0) return false;
    size_t count;
    const Def *defs = _defs_of(s->m, name, &count);
    LinkSearch inner = *s;
    inner.depth--;
    for (size_t i = 0; i < count; i++)
        if (defs[i].kind == DEF_SET && defs[i].value && defs[i].value->type != CIOPT_NODE_BINARY_OP &&
            ciopt_any_node(defs[i].value, _is_link_from, &inner)) return true;
    return false;
}

static void _measure_recursion(CioptNode *node, void *ctx)
{
    RecursionShape *s = (RecursionShape *)ctx;
    const Model *m = s->m;
    CioptNode *body = m->current->node->data.func_def.body;

    if (_is_recursive_call(m, node)) {
        bool to_self = _find_function(m, node->data.call.name) == m->current;
        const CioptNodeList *args = &node->data.call.args;
        const CioptNodeList *params = s->params ? &s->params->data.block.stmts : NULL;
        if (s->calls_count < 2) s->calls[s->calls_count] = node;
        s->calls_count++;
        if (s->repeating_loops > 0) s->in_loop = true;

        int unchanged = 0, stepped = 0;
        for (size_t i = 0; params && i < args->count; i++) {
            CioptNode *arg = args->nodes[i];
            const char *param = to_self && i < params->count ? _identifier(params->nodes[i]) : NULL;
            if (param && _names_match(arg, (void *)param)) { unchanged++; continue; }

            LinkSearch link = { m, param, s->params, 2 };
            if (arg->type != CIOPT_NODE_BINARY_OP && ciopt_any_node(arg, _is_link_from, &link))
                s->follows_links = true;

            /* Only a parameter that some condition tests can end the recursion */
            ConditionUse use = { param };
            if (param && !ciopt_any_node(body, _is_condition_using, &use)) continue;
            if (_scale_of(m, arg, body, s->params, NULL) & SCALE_DOWN) s->divides = true;
            else if (arg->type == CIOPT_NODE_BINARY_OP && _is_op(arg->data.binary_op.op, "+", "-") &&
                     ciopt_any_node(arg, _shares_name, s->params)) {
                s->steps = true;
                if (_is_fixed(m, arg->data.binary_op.right, FIXED_DEPTH)) stepped++;
            } else if (!_is_fixed(m, arg, FIXED_DEPTH)) {
                s->unclear = true;
            }
        }
        if (stepped != 1 || (size_t)(unchanged + stepped) != args->count) s->repeats_arguments = false;
    }

    bool repeats = ciopt_node_is_loop(node->type) && !node->constant_loop;
    s->repeating_loops += repeats;
    ciopt_node_visit_children(node, _measure_recursion, s);
    s->repeating_loops -= repeats;
}

typedef struct {
    const Model *m;
    CioptNode *params;
} LocalSearch;

static bool _is_local(CioptNode *node, void *ctx)
{
    const LocalSearch *s = (const LocalSearch *)ctx;
    size_t count;
    return _identifier(node) && !_shares_name(node, s->params) &&
           _defs_of(s->m, _identifier(node), &count) != NULL;
}

/* sort(lo, p - 1) and sort(p + 1, hi): each call keeps a different end of the
 * range, and the other end is a split point worked out in the function. */
static bool _splits_range(const Model *m, CioptNode *params, const CioptNode *a, const CioptNode *b)
{
    const CioptNodeList *x = &a->data.call.args, *y = &b->data.call.args;
    if (!params || x->count != y->count || x->count != params->data.block.stmts.count) return false;
    LocalSearch local = { m, params };
    bool first = false, second = false;
    for (size_t i = 0; i < x->count; i++) {
        void *param = (void *)_identifier(params->data.block.stmts.nodes[i]);
        bool same_x = param && _names_match(x->nodes[i], param);
        bool same_y = param && _names_match(y->nodes[i], param);
        if (same_x && !same_y && ciopt_any_node(y->nodes[i], _is_local, &local)) first = true;
        if (!same_x && same_y && ciopt_any_node(x->nodes[i], _is_local, &local)) second = true;
    }
    return first && second;
}

/* Arrays that remember work: `if (seen[v]) return; seen[v] = 1;` or
 * `memo[n] = f(n - 1) + f(n - 2);`. Each entry is then handled only once. */
typedef struct {
    const Model *m;
    const char *array;
    int dimensions;
    bool stores_result;
    bool has_mark;
    long long mark;
    bool unmarks;
} Memory;

static const char *_array_of(CioptNode *node, int *dimensions)
{
    *dimensions = 0;
    while (node && node->type == CIOPT_NODE_SUBSCRIPT) {
        node = node->data.subscript.object;
        (*dimensions)++;
    }
    return *dimensions ? _identifier(node) : NULL;
}

static bool _contains_recursive_call(CioptNode *node, void *ctx)
{
    return _is_recursive_call((const Model *)ctx, node);
}

static void _find_memory(CioptNode *node, void *ctx)
{
    Memory *memory = (Memory *)ctx;
    if (node->type == CIOPT_NODE_ASSIGNMENT) {
        int dimensions;
        const char *array = _array_of(node->data.assignment.target, &dimensions);
        CioptNode *value = node->data.assignment.value;
        ConditionUse use = { array };
        CioptNode *body = memory->m->current->node->data.func_def.body;
        if (array && value && ciopt_any_node(body, _is_condition_using, &use)) {
            if (ciopt_any_node(value, _contains_recursive_call, (void *)memory->m)) {
                memory->stores_result = true;
                memory->array = array;
                memory->dimensions = dimensions;
            } else if (value->type == CIOPT_NODE_INT_LITERAL && !memory->stores_result) {
                long long mark = value->data.int_literal.value;
                if (memory->has_mark && strcmp(memory->array, array) == 0 && memory->mark != mark)
                    memory->unmarks = true;     /* backtracking: entries are reused */
                memory->has_mark = true;
                memory->mark = mark;
                memory->array = array;
                memory->dimensions = dimensions;
            }
        }
    }
    ciopt_node_visit_children(node, _find_memory, memory);
}

static Cost _recursion_cost(Model *m, Cost work)
{
    Function *f = m->current;
    ComplexityResult *r = f->result;
    CioptNode *body = f->node->data.func_def.body;
    RecursionShape s = { .m = m, .params = f->node->data.func_def.params, .repeats_arguments = true };
    _measure_recursion(body, &s);
    Paths paths = _paths(m, body);
    int most = _larger(paths.falls ? paths.fall_max : 0, paths.leaves ? paths.leave_max : 0);
    int fewest = !paths.falls ? paths.leave_min : !paths.leaves ? paths.fall_min :
                 _smaller(paths.fall_min, paths.leave_min);

    Memory memory = { .m = m };
    _find_memory(body, &memory);
    bool visits_once = memory.stores_result || (memory.has_mark && !memory.unmarks);

    Cost cost;
    double confidence;
    const char *how;
    if (visits_once && (s.in_loop || most > 1)) {
        cost = _times(work, COST_1);
        for (int i = 0; i < memory.dimensions; i++) cost = _times(cost, COST_N);
        confidence = 0.4;
        how = "remembers what it has already handled";
    } else if (s.follows_links) {
        /* A loop here goes over child nodes, each of which is visited once */
        cost = s.in_loop ? COST_N : _times(COST_N, work);
        confidence = 0.75;
        how = "visits each node of a linked structure";
    } else if (s.in_loop && s.steps && !s.divides && !s.unclear) {
        cost = COST_FACTORIAL;
        confidence = 0.6;
        how = "calls itself inside a loop";
    } else if (s.in_loop) {
        cost = COST_UNKNOWN;
        confidence = 0.2;
        how = "calls itself inside a loop, and how its input shrinks was not recognized";
    } else if (s.divides) {
        confidence = 0.8;
        how = "divides its input";
        if (most <= 1) cost = work.n_power == 0 ? _times(COST_LOG_N, work) : work;
        else if (most == 2) cost = work.n_power == 0 ? _max(COST_N, work) :
                                   work.n_power == 1 ? _times(COST_LOG_N, work) : work;
        else { cost = _max(COST_N_SQUARED, work); confidence = 0.5; }
    } else if (most <= 1) {
        cost = _times(COST_N, work);
        confidence = s.steps ? 0.8 : 0.5;
        how = "goes one step deeper each time";
    } else if (s.calls_count == 2 && _splits_range(m, s.params, s.calls[0], s.calls[1])) {
        cost = _times(COST_N, work);
        confidence = 0.7;
        how = "splits a range at an uneven point in the worst case";
    } else if (!s.steps || s.unclear) {
        cost = COST_UNKNOWN;
        confidence = 0.2;
        how = "how its input shrinks was not recognized";
    } else {
        cost = COST_EXPONENTIAL;
        confidence = 0.8;
        how = "branches without dividing its input";
        if (s.repeats_arguments)
            _warn(r, "Function '%.80s' at line %d solves the same subproblems again and again. "
                     "Store results it has already computed.", r->function_name, r->lineno);
    }
    if (fewest > 0)
        _warn(r, "Function '%.80s' at line %d has no path that ends the recursion.",
              r->function_name, r->lineno);
    _limit_confidence(r, confidence);
    _explain(r, "recursion", cost, r->lineno, "Recursion with up to %s per run: %s",
             s.in_loop ? "n calls" : most == 1 ? "1 call" : "several calls", how);
    return cost;
}

/* =========================================================================
 * Whole functions and programs
 * ========================================================================= */

static bool _jumps_back(CioptNode *node, void *ctx)
{
    /* A goto placed after its label, as in `again: ... goto again;` */
    Model *m = (Model *)ctx;
    if (node->type != CIOPT_NODE_GOTO || !node->data.goto_stmt.name) return false;
    size_t count;
    char key[256];
    snprintf(key, sizeof(key), ":%s", node->data.goto_stmt.name);
    const Def *labels = _defs_of(m, key, &count);
    return count > 0 && labels[0].order < node->order;
}

typedef struct {
    Model *m;
    char **keys;
    size_t count;
} LabelNames;

/* Labels share the definition table under a name no variable can have. */
static bool _collect_label(CioptNode *node, void *ctx)
{
    LabelNames *names = (LabelNames *)ctx;
    if (node->type == CIOPT_NODE_LABEL && node->data.label.name) {
        size_t len = strlen(node->data.label.name);
        char *key = (char *)malloc(len + 2);
        char **grown = key ? (char **)realloc(names->keys, (names->count + 1) * sizeof(char *)) : NULL;
        if (!grown) { free(key); return false; }
        key[0] = ':';
        memcpy(key + 1, node->data.label.name, len + 1);
        names->keys = grown;
        grown[names->count++] = key;
        _add_def(names->m, key, NULL, DEF_SET, false, node->order);
    }
    return false;
}

static void _estimate_function(Model *m, Function *f, bool recursive)
{
    CioptNode *body = f->node->data.func_def.body;
    m->current = f;
    m->defs_count = 0;
    m->next_order = 1;
    m->guard = 0;
    m->constant_loops = NULL;
    m->loop_depth = 0;
    if (!body) return;

    _collect_defs(body, m);
    LabelNames labels = { m, NULL, 0 };
    ciopt_any_node(body, _collect_label, &labels);
    if (m->defs_count > 1) qsort(m->defs, m->defs_count, sizeof(Def), _compare_defs);

    Cost cost = _cost(m, body, NULL, NULL);
    if (recursive) cost = _recursion_cost(m, cost);
    if (ciopt_any_node(body, _jumps_back, m)) {
        _explain(f->result, "note", COST_UNKNOWN, f->node->lineno,
                 "Loops with goto, which is not analyzed. The rest costs %s", _name(cost));
        _limit_confidence(f->result, 0.2);
        cost = COST_UNKNOWN;
    }
    if (f->node->data.func_def.has_syntax_error) {
        _explain(f->result, "note", cost, f->node->lineno,
                 "Part of this function could not be parsed, so its cost may be higher");
        _limit_confidence(f->result, 0.4);
    }
    f->cost = cost;
    f->result->estimated_complexity = _to_class(cost);

    for (size_t i = 0; i < labels.count; i++) free(labels.keys[i]);
    free(labels.keys);
}

static bool _collect_callee(CioptNode *node, void *ctx)
{
    Model *m = (Model *)ctx;
    const Function *callee = node->type == CIOPT_NODE_CALL ? _find_function(m, node->data.call.name) : NULL;
    if (!callee) return false;
    Function *f = m->current;
    if (f->callees_count == f->callees_capacity) {
        size_t capacity = f->callees_capacity ? f->callees_capacity * 2 : 8;
        size_t *grown = (size_t *)realloc(f->callees, capacity * sizeof(size_t));
        if (!grown) { m->out_of_memory = true; return true; }
        f->callees = grown;
        f->callees_capacity = capacity;
    }
    f->callees[f->callees_count++] = (size_t)(callee - m->functions);
    return false;
}

/* Tarjan's algorithm, written without recursion so that a long chain of calls
 * cannot exhaust the stack. Groups functions that call each other, and visits
 * callees before their callers, so every cost is known by the time it is used. */
static bool _estimate_in_call_order(Model *m)
{
    size_t n = m->functions_count;
    typedef struct { size_t index, low, next; bool on_stack; } Visit;
    Visit *visits = (Visit *)calloc(n, sizeof(Visit));
    size_t *path = (size_t *)malloc(n * sizeof(size_t));
    size_t *stack = (size_t *)malloc(n * sizeof(size_t));
    bool ok = visits && path && stack;
    size_t counter = 0, stack_size = 0, components = 0;

    for (size_t root = 0; ok && root < n; root++) {
        if (visits[root].index) continue;
        size_t path_size = 0;
        path[path_size++] = root;
        while (path_size > 0) {
            size_t v = path[path_size - 1];
            Function *f = &m->functions[v];
            if (!visits[v].index) {
                visits[v].index = visits[v].low = ++counter;
                visits[v].on_stack = true;
                stack[stack_size++] = v;
            }
            if (visits[v].next < f->callees_count) {
                size_t w = f->callees[visits[v].next++];
                if (!visits[w].index) path[path_size++] = w;
                else if (visits[w].on_stack && visits[w].index < visits[v].low)
                    visits[v].low = visits[w].index;
                continue;
            }
            path_size--;
            if (path_size > 0 && visits[v].low < visits[path[path_size - 1]].low)
                visits[path[path_size - 1]].low = visits[v].low;
            if (visits[v].low != visits[v].index) continue;

            size_t first = stack_size;
            components++;
            do {
                first--;
                visits[stack[first]].on_stack = false;
                m->functions[stack[first]].component = components;
            } while (stack[first] != v);
            bool recursive = stack_size - first > 1;
            for (size_t i = 0; i < f->callees_count; i++)
                if (f->callees[i] == v) recursive = true;
            for (size_t i = first; i < stack_size; i++)
                _estimate_function(m, &m->functions[stack[i]], recursive);
            stack_size = first;
        }
    }
    free(visits);
    free(path);
    free(stack);
    return ok;
}

ComplexityResult **estimate_program_complexity(CioptNode *program, size_t *count)
{
    if (count) *count = 0;
    if (!program || program->type != CIOPT_NODE_PROGRAM || !count) return NULL;

    const CioptNodeList *stmts = &program->data.block.stmts;
    Model m = { 0 };
    m.functions = (Function *)calloc(stmts->count + 1, sizeof(Function));
    m.index = hashmap_create(64);
    ComplexityResult **results = (ComplexityResult **)calloc(stmts->count + 1, sizeof(*results));
    bool ok = m.functions && m.index && results;

    for (size_t i = 0; ok && i < stmts->count; i++) {
        CioptNode *node = stmts->nodes[i];
        if (node->type != CIOPT_NODE_FUNCTION_DEF) continue;
        Function *f = &m.functions[m.functions_count++];
        f->node = node;
        f->result = _result_create(node);
        ok = f->result != NULL;
        /* With #if/#else a function may be defined twice; the first one counts */
        if (ok && !hashmap_contains(m.index, node->data.func_def.name))
            ok = hashmap_put(m.index, node->data.func_def.name,
                             (void *)(uintptr_t)m.functions_count) == 0;
    }
    for (size_t i = 0; ok && i < m.functions_count; i++) {
        m.current = &m.functions[i];
        ciopt_any_node(m.current->node->data.func_def.body, _collect_callee, &m);
    }
    ok = ok && !m.out_of_memory && _estimate_in_call_order(&m) && !m.out_of_memory;

    for (size_t i = 0; m.functions && i < m.functions_count; i++) {
        if (ok) results[(*count)++] = m.functions[i].result;
        else complexity_result_free(m.functions[i].result);
        free(m.functions[i].callees);
    }
    free(m.functions);
    free(m.defs);
    hashmap_free(m.index, NULL);
    if (!ok) { free(results); return NULL; }
    return results;
}
