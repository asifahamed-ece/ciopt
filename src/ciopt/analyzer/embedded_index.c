#include "embedded_index.h"
#include "control_flow.h"
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    VARIABLE_LOCAL = 1,
    VARIABLE_CHANGED = 2,
    VARIABLE_TESTS_CONTEXT = 4
} VariableFlags;

typedef struct {
    FileIndex *index;
    EmbeddedFunction *function;
} Collector;

/* =========================================================================
 * Names
 * ========================================================================= */

bool name_in(const char *name, const char *const *names, size_t count)
{
    for (size_t i = 0; name && i < count; i++)
        if (strcmp(name, names[i]) == 0) return true;
    return false;
}

static unsigned _flags(const EmbeddedFunction *function, const char *name)
{
    return (unsigned)(uintptr_t)hashmap_get(function->variables, name);
}

static void _add_flags(Collector *c, const char *name, unsigned flags)
{
    if (!name) return;
    if (!c->function->variables) c->function->variables = hashmap_create(0);
    flags |= _flags(c->function, name);
    if (hashmap_put(c->function->variables, name, (void *)(uintptr_t)flags) != 0)
        c->index->failed = true;
}

bool is_local(const EmbeddedFunction *function, const char *name)
{
    return (_flags(function, name) & VARIABLE_LOCAL) != 0;
}

bool is_unchanged_local(const EmbeddedFunction *function, const char *name)
{
    return (_flags(function, name) & (VARIABLE_LOCAL | VARIABLE_CHANGED)) == VARIABLE_LOCAL;
}

int find_function(const FileIndex *index, const char *name)
{
    return (int)(intptr_t)hashmap_get(index->by_name, name) - 1;
}

const CioptNode *without_casts(const CioptNode *node)
{
    while (node && node->type == CIOPT_NODE_CAST) node = node->data.cast.expr;
    return node;
}

int referenced_function(const FileIndex *index, const EmbeddedFunction *from,
                        const CioptNode *argument)
{
    const CioptNode *node = without_casts(argument);
    if (node && node->type == CIOPT_NODE_UNARY_OP && node->data.unary_op.op &&
        strcmp(node->data.unary_op.op, "&") == 0)
        node = without_casts(node->data.unary_op.operand);
    if (!node || node->type != CIOPT_NODE_IDENTIFIER) return -1;
    const char *name = node->data.identifier.name;
    return is_local(from, name) ? -1 : find_function(index, name);
}

/* =========================================================================
 * Questions such as xPortInIsrContext(), in_isr or IS_IRQ_MODE()
 * ========================================================================= */

/* Does the name contain this word, at its start, after _ or at a capital? */
static bool _has_word(const char *name, const char *word)
{
    for (size_t i = 0; name[i]; i++) {
        if (i > 0 && name[i - 1] != '_' &&
            !(isupper((unsigned char)name[i]) && islower((unsigned char)name[i - 1])))
            continue;
        size_t at = i, n = 0;
        while (word[n]) {
            if (name[at] == '_') { at++; continue; }
            if (tolower((unsigned char)name[at]) != word[n]) break;
            at++;
            n++;
        }
        if (!word[n]) return true;
    }
    return false;
}

static bool _names_context(const char *name, bool is_call)
{
    static const char *const words[] = {
        "inisr", "inirq", "isisr", "isirq", "isinisr", "insideinterrupt", "ininterrupt",
        "handlermode", "isrcontext", "irqcontext", "interruptcontext", "ipsr", "icsr",
    };
    static const char *const origins[] = { "fromisr", "fromirq", "frominterrupt" };
    if (!name) return false;
    for (size_t i = 0; i < COUNT_OF(words); i++)
        if (_has_word(name, words[i])) return true;
    /* As a call, ...FromISR is an ordinary API function */
    for (size_t i = 0; !is_call && i < COUNT_OF(origins); i++)
        if (_has_word(name, origins[i])) return true;
    return !is_call && strcmp(name, "isr") == 0;
}

static bool _is_context_test(CioptNode *node, void *ctx)
{
    const Collector *c = (const Collector *)ctx;
    if (node->type == CIOPT_NODE_CALL) {
        int target = find_function(c->index, node->data.call.name);
        return _names_context(node->data.call.name, true) ||
               (target >= 0 && c->index->functions[target].tests_context);
    }
    if (node->type == CIOPT_NODE_MEMBER_ACCESS)
        return _names_context(node->data.member_access.member, false);
    if (node->type != CIOPT_NODE_IDENTIFIER) return false;
    const char *name = node->data.identifier.name;
    return _names_context(name, false) ||
           (_flags(c->function, name) & VARIABLE_TESTS_CONTEXT) != 0;
}

bool tests_context(const FileIndex *index, const EmbeddedFunction *function, CioptNode *node)
{
    Collector c = { (FileIndex *)index, (EmbeddedFunction *)function };
    return ciopt_any_node(node, _is_context_test, &c);
}

/* =========================================================================
 * Building the index
 * ========================================================================= */

static bool _returns_constant(CioptNode *node, void *ctx)
{
    (void)ctx;
    if (node->type != CIOPT_NODE_RETURN) return false;
    const CioptNode *value = without_casts(node->data.return_stmt.value);
    return value && (value->type == CIOPT_NODE_INT_LITERAL || value->type == CIOPT_NODE_IDENTIFIER);
}

static void _collect_variables(CioptNode *node, void *ctx)
{
    Collector *c = (Collector *)ctx;
    const CioptNode *changed = NULL;
    CioptNode *value = NULL;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return;
        case CIOPT_NODE_VARIABLE_DECL:
            value = node->data.var_decl.init;
            _add_flags(c, node->data.var_decl.name, VARIABLE_LOCAL |
                       (tests_context(c->index, c->function, value) ? VARIABLE_TESTS_CONTEXT : 0u));
            break;
        case CIOPT_NODE_ASSIGNMENT:
            changed = node->data.assignment.target;
            value = node->data.assignment.value;
            break;
        case CIOPT_NODE_UNARY_OP: {
            const char *op = node->data.unary_op.op;
            if (op && (strcmp(op, "&") == 0 || strcmp(op, "++") == 0 || strcmp(op, "--") == 0))
                changed = node->data.unary_op.operand;
            break;
        }
        case CIOPT_NODE_RETURN:
            if (tests_context(c->index, c->function, node->data.return_stmt.value))
                c->function->tests_context = true;
            break;
        case CIOPT_NODE_IF:
            if (tests_context(c->index, c->function, node->data.if_stmt.condition) &&
                ciopt_any_node(node->data.if_stmt.then_body, _returns_constant, NULL))
                c->function->tests_context = true;
            break;
        default:
            break;
    }
    if (changed && changed->type == CIOPT_NODE_IDENTIFIER)
        _add_flags(c, changed->data.identifier.name, VARIABLE_CHANGED |
                   (tests_context(c->index, c->function, value) ? VARIABLE_TESTS_CONTEXT : 0u));
    ciopt_node_visit_children(node, _collect_variables, c);
}

static void _collect_calls(CioptNode *node, void *ctx)
{
    Collector *c = (Collector *)ctx;
    FileIndex *index = c->index;
    if (node->type == CIOPT_NODE_FUNCTION_DEF) return;
    if (node->type == CIOPT_NODE_CALL) {
        if (index->call_count == index->call_capacity) {
            size_t capacity = index->call_capacity ? index->call_capacity * 2 : 64;
            CallSite *grown = (CallSite *)realloc(index->calls, capacity * sizeof(CallSite));
            if (!grown) { index->failed = true; return; }
            index->calls = grown;
            index->call_capacity = capacity;
        }
        const char *name = node->data.call.callee ? NULL : node->data.call.name;
        if (name && (is_local(c->function, name) || hashmap_contains(index->globals, name)))
            name = NULL;
        CallSite *site = &index->calls[index->call_count++];
        site->node = node;
        site->name = name;
        site->target = name ? find_function(index, name) : -1;
        site->reported = false;
        c->function->call_count++;
    }
    ciopt_node_visit_children(node, _collect_calls, c);
}

static void _add_function(FileIndex *index, size_t i, CioptNode *node)
{
    EmbeddedFunction *function = &index->functions[i];
    function->node = node;
    function->name = node->data.func_def.name ? node->data.func_def.name : "";
    function->next_same = find_function(index, function->name);
    if (function->next_same >= 0) {
        function->has_twin = true;
        index->functions[function->next_same].has_twin = true;
    }
    if (hashmap_put(index->by_name, function->name, (void *)(intptr_t)(i + 1)) != 0)
        index->failed = true;
}

static void _add_global(CioptNode *node, void *ctx)
{
    FileIndex *index = (FileIndex *)ctx;
    if (node->type == CIOPT_NODE_COMMA) {
        ciopt_node_visit_children(node, _add_global, index);
    } else if (node->type == CIOPT_NODE_VARIABLE_DECL && node->data.var_decl.name &&
               hashmap_put(index->globals, node->data.var_decl.name, index) != 0) {
        index->failed = true;
    }
}

static void _collect_function(FileIndex *index, EmbeddedFunction *function,
                              CioptVisitor collect)
{
    Collector c = { index, function };
    if (function->node->data.func_def.body) collect(function->node->data.func_def.body, &c);
}

static void _add_params(FileIndex *index, EmbeddedFunction *function)
{
    Collector c = { index, function };
    const CioptNode *params = function->node->data.func_def.params;
    for (size_t i = 0; params && i < params->data.block.stmts.count; i++)
        _add_flags(&c, params->data.block.stmts.nodes[i]->data.identifier.name, VARIABLE_LOCAL);
}

bool file_index_build(FileIndex *index, CioptNode *program, const AnalysisConfig *config,
                      PatternAnalysis **patterns, size_t count)
{
    memset(index, 0, sizeof(*index));
    index->config = config;
    index->patterns = patterns;
    index->by_name = hashmap_create(count * 2);
    index->globals = hashmap_create(0);
    index->functions = (EmbeddedFunction *)calloc(count + 1, sizeof(EmbeddedFunction));
    if (!index->by_name || !index->globals || !index->functions || count >= INT_MAX) {
        index->failed = true;
        return false;
    }
    for (size_t i = 0; i < program->data.block.stmts.count; i++) {
        CioptNode *node = program->data.block.stmts.nodes[i];
        if (node->type != CIOPT_NODE_FUNCTION_DEF) _add_global(node, index);
        else if (index->count < count) _add_function(index, index->count++, node);
    }
    for (size_t i = 0; i < index->count; i++) _add_params(index, &index->functions[i]);
    /* Twice, because a helper may be defined below its caller */
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < index->count; i++)
            _collect_function(index, &index->functions[i], _collect_variables);
    for (size_t i = 0; i < index->count; i++) {
        index->functions[i].first_call = index->call_count;
        _collect_function(index, &index->functions[i], _collect_calls);
    }
    return !index->failed;
}

void file_index_free(FileIndex *index)
{
    for (size_t i = 0; i < index->count; i++)
        hashmap_free(index->functions[i].variables, NULL);
    free(index->functions);
    free(index->calls);
    hashmap_free(index->by_name, NULL);
    hashmap_free(index->globals, NULL);
}

/* =========================================================================
 * Values
 * ========================================================================= */

static Value _known(long long number)
{
    Value value = { VALUE_KNOWN, number };
    return value;
}

static Value _undecided(ValueKind kind)
{
    Value value = { kind, 0 };
    return value;
}

/* The parser writes 2 for enumerators and for macros it cannot compute. */
static Value _literal(long long number)
{
    return number == 2 ? _undecided(VALUE_UNPROVEN) : _known(number);
}

static Value _constant(const char *name)
{
    static const char *const ones[] = { "pdTRUE", "pdPASS", "TRUE", "true" };
    static const char *const zeros[] = { "pdFALSE", "pdFAIL", "FALSE", "false", "NULL" };
    static const char *const forever[] = { "portMAX_DELAY", "osWaitForever" };
    if (name_in(name, ones, COUNT_OF(ones))) return _known(1);
    if (name_in(name, zeros, COUNT_OF(zeros))) return _known(0);
    if (name_in(name, forever, COUNT_OF(forever))) return _known(0xffffffffLL);
    for (const char *p = name; *p; p++)
        if (islower((unsigned char)*p)) return _undecided(VALUE_UNKNOWN);
    return _undecided(VALUE_UNPROVEN);
}

static Value _variable(const EmbeddedFunction *function, const Value *arguments, const char *name)
{
    if (!name) return _undecided(VALUE_UNKNOWN);
    if (!is_local(function, name)) return _constant(name);
    const CioptNode *params = function->node->data.func_def.params;
    if (arguments && params && is_unchanged_local(function, name)) {
        const CioptNodeList *list = &params->data.block.stmts;
        for (size_t i = 0; i < list->count && i < MAX_TRACKED_PARAMS; i++)
            if (list->nodes[i]->data.identifier.name &&
                strcmp(list->nodes[i]->data.identifier.name, name) == 0) return arguments[i];
    }
    return _undecided(VALUE_UNKNOWN);
}

static Value _either_kind(Value a, Value b)
{
    bool unknown = a.kind == VALUE_UNKNOWN || b.kind == VALUE_UNKNOWN;
    return _undecided(unknown ? VALUE_UNKNOWN : VALUE_UNPROVEN);
}

static bool _is_number(Value value, bool truth)
{
    return value.kind == VALUE_KNOWN && (value.number != 0) == truth;
}

static Value _logical(Value a, Value b, bool is_and)
{
    if (_is_number(a, !is_and) || _is_number(b, !is_and)) return _known(!is_and);
    if (a.kind == VALUE_KNOWN && b.kind == VALUE_KNOWN) return _known(is_and);
    bool unproven = a.kind == VALUE_UNPROVEN || b.kind == VALUE_UNPROVEN;
    return _undecided(unproven ? VALUE_UNPROVEN : VALUE_UNKNOWN);
}

static Value _binary(const char *op, Value a, Value b)
{
    if (strcmp(op, "&&") == 0) return _logical(a, b, true);
    if (strcmp(op, "||") == 0) return _logical(a, b, false);
    if (_is_number(a, false) && (strcmp(op, "*") == 0 || strcmp(op, "/") == 0)) return a;
    if (a.kind == VALUE_KNOWN && b.kind == VALUE_KNOWN) {
        if (strcmp(op, "==") == 0) return _known(a.number == b.number);
        if (strcmp(op, "!=") == 0) return _known(a.number != b.number);
        if (strcmp(op, "<") == 0) return _known(a.number < b.number);
        if (strcmp(op, ">") == 0) return _known(a.number > b.number);
        if (strcmp(op, "<=") == 0) return _known(a.number <= b.number);
        if (strcmp(op, ">=") == 0) return _known(a.number >= b.number);
    }
    return _either_kind(a, b);
}

Value evaluate(const EmbeddedFunction *function, const Value *arguments, const CioptNode *node)
{
    node = without_casts(node);
    if (!node) return _undecided(VALUE_UNKNOWN);
    switch (node->type) {
        case CIOPT_NODE_INT_LITERAL:
            return _literal(node->data.int_literal.value);
        case CIOPT_NODE_IDENTIFIER:
            return _variable(function, arguments, node->data.identifier.name);
        case CIOPT_NODE_UNARY_OP: {
            Value value = evaluate(function, arguments, node->data.unary_op.operand);
            bool negates = node->data.unary_op.op && strcmp(node->data.unary_op.op, "!") == 0;
            if (negates && value.kind == VALUE_KNOWN) return _known(!value.number);
            return _either_kind(value, value);
        }
        case CIOPT_NODE_BINARY_OP:
            return _binary(node->data.binary_op.op ? node->data.binary_op.op : "",
                           evaluate(function, arguments, node->data.binary_op.left),
                           evaluate(function, arguments, node->data.binary_op.right));
        case CIOPT_NODE_CALL:
            if (node->data.call.name && strcmp(node->data.call.name, "pdMS_TO_TICKS") == 0 &&
                node->data.call.args.count == 1) {
                Value ms = evaluate(function, arguments, node->data.call.args.nodes[0]);
                if (_is_number(ms, false)) return ms;
            }
            return _undecided(VALUE_UNKNOWN);
        default:
            return _undecided(VALUE_UNKNOWN);
    }
}

bool evaluate_arguments(const FileIndex *index, const EmbeddedFunction *caller,
                        const Value *arguments, const CioptNode *call, ArgumentValues out)
{
    bool any = false;
    const CioptNodeList *args = &call->data.call.args;
    for (size_t i = 0; i < MAX_TRACKED_PARAMS; i++) {
        out[i] = _undecided(VALUE_UNKNOWN);
        if (i >= args->count) continue;
        out[i] = tests_context(index, caller, args->nodes[i])
            ? _undecided(VALUE_UNPROVEN) : evaluate(caller, arguments, args->nodes[i]);
        if (out[i].kind != VALUE_UNKNOWN) any = true;
    }
    return any;
}

void report_finding(FileIndex *index, size_t function, const char *rule, PatternSeverity severity,
                    int lineno, int end_lineno, const char *description,
                    const char *suggestion, const char *call_path)
{
    PatternAnalysis *patterns = index->patterns[function];
    if (patterns && pattern_analysis_add_embedded(patterns, rule, severity, lineno, end_lineno,
                                                  description, suggestion, call_path) != 0)
        index->failed = true;
}
