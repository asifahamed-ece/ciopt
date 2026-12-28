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
    VARIABLE_TESTS_CONTEXT = 4,
    VARIABLE_FROM_PARAMETER = 8
} VariableFlags;

typedef struct {
    FileIndex *index;
    EmbeddedFunction *function;
    bool from_parameter;    /* what changes here depends on a parameter */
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

bool contains_word(const char *name, const char *const *words, size_t count)
{
    for (; name && *name; name++)
        for (size_t i = 0; i < count; i++) {
            size_t n = 0;
            while (words[i][n] && tolower((unsigned char)name[n]) == words[i][n]) n++;
            if (!words[i][n]) return true;
        }
    return false;
}

bool matches_name(const char *pattern, const char *name)
{
    size_t length = strlen(pattern);
    return pattern[length - 1] == '*' ? strncmp(name, pattern, length - 1) == 0
                                      : strcmp(name, pattern) == 0;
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

bool is_context_word(const char *name, bool is_call)
{
    static const char *const words[] = {
        "inisr", "inirq", "isisr", "isirq", "insideinterrupt", "ininterrupt",
        "interruptnesting", "canyield", "irqactive",
        "handlermode", "isrcontext", "irqcontext", "interruptcontext", "inexception", "ipsr", "icsr",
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
        return is_context_word(node->data.call.name, true) ||
               (target >= 0 && c->index->functions[target].tests_context) ||
               macro_has_word(c->index, node->data.call.name, is_context_word);
    }
    if (node->type == CIOPT_NODE_MEMBER_ACCESS)
        return is_context_word(node->data.member_access.member, false);
    if (node->type != CIOPT_NODE_IDENTIFIER) return false;
    const char *name = node->data.identifier.name;
    return is_context_word(name, false) ||
           (_flags(c->function, name) & VARIABLE_TESTS_CONTEXT) != 0 ||
           macro_has_word(c->index, name, is_context_word);
}

bool tests_context(const FileIndex *index, const EmbeddedFunction *function, CioptNode *node)
{
    Collector c = { (FileIndex *)index, (EmbeddedFunction *)function, false };
    return ciopt_any_node(node, _is_context_test, &c);
}

static bool _is_from_parameter(CioptNode *node, void *ctx)
{
    return node->type == CIOPT_NODE_IDENTIFIER &&
           (_flags((const EmbeddedFunction *)ctx, node->data.identifier.name) &
            VARIABLE_FROM_PARAMETER) != 0;
}

bool depends_on_parameter(const EmbeddedFunction *function, CioptNode *node)
{
    return ciopt_any_node(node, _is_from_parameter, (void *)function);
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

/* The variable that owns a.b, a->b, a[i] or a itself. */
static const char *_owner(const CioptNode *node)
{
    while (node && (node->type == CIOPT_NODE_MEMBER_ACCESS || node->type == CIOPT_NODE_SUBSCRIPT))
        node = node->type == CIOPT_NODE_SUBSCRIPT ? node->data.subscript.object
                                                  : node->data.member_access.object;
    return node && node->type == CIOPT_NODE_IDENTIFIER ? node->data.identifier.name : NULL;
}

static unsigned _origin(const Collector *c, CioptNode *value)
{
    unsigned flags = 0;
    if (tests_context(c->index, c->function, value)) flags |= VARIABLE_TESTS_CONTEXT;
    if (c->from_parameter || depends_on_parameter(c->function, value))
        flags |= VARIABLE_FROM_PARAMETER;
    return flags;
}

static void _add_prototype(FileIndex *index, const CioptNode *node)
{
    if (node->data.func_decl.is_noreturn && node->data.func_decl.name &&
        hashmap_put(index->noreturns, node->data.func_decl.name, index) != 0)
        index->failed = true;
}

static void _collect_variables(CioptNode *node, void *ctx)
{
    Collector *c = (Collector *)ctx;
    Collector inner = *c;
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            return;
        case CIOPT_NODE_FUNCTION_DECL:
            _add_prototype(c->index, node);
            break;
        case CIOPT_NODE_VARIABLE_DECL:
            _add_flags(c, node->data.var_decl.name,
                       VARIABLE_LOCAL | _origin(c, node->data.var_decl.init));
            break;
        case CIOPT_NODE_ASSIGNMENT:
            _add_flags(c, _owner(node->data.assignment.target),
                       VARIABLE_CHANGED | _origin(c, node->data.assignment.value));
            break;
        case CIOPT_NODE_UNARY_OP: {
            const char *op = node->data.unary_op.op;
            if (op && (strcmp(op, "&") == 0 || strcmp(op, "++") == 0 || strcmp(op, "--") == 0))
                _add_flags(c, _owner(node->data.unary_op.operand),
                           VARIABLE_CHANGED | _origin(c, NULL));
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
            inner.from_parameter |= depends_on_parameter(c->function, node->data.if_stmt.condition);
            break;
        case CIOPT_NODE_SWITCH:
            inner.from_parameter |= depends_on_parameter(c->function, node->data.switch_stmt.value);
            break;
        case CIOPT_NODE_CALL:
            /* In read_flag(device, &wait) the result depends on the device */
            inner.from_parameter |= depends_on_parameter(c->function, node);
            break;
        default:
            if (ciopt_node_is_loop(node->type))
                inner.from_parameter |= depends_on_parameter(c->function, ciopt_loop_condition(node));
            break;
    }
    ciopt_node_visit_children(node, _collect_variables, &inner);
}

static void _add_call(Collector *c, CallSite site)
{
    FileIndex *index = c->index;
    if (index->call_count == index->call_capacity) {
        size_t capacity = index->call_capacity ? index->call_capacity * 2 : 64;
        CallSite *grown = (CallSite *)realloc(index->calls, capacity * sizeof(CallSite));
        if (!grown) { index->failed = true; return; }
        index->calls = grown;
        index->call_capacity = capacity;
    }
    index->calls[index->call_count++] = site;
    c->function->call_count++;
}

static void _collect_calls(CioptNode *node, void *ctx)
{
    Collector *c = (Collector *)ctx;
    FileIndex *index = c->index;
    if (node->type == CIOPT_NODE_FUNCTION_DEF) return;
    if (node->type == CIOPT_NODE_CALL || node->type == CIOPT_NODE_IDENTIFIER) {
        CallSite site = resolve_call(index, c->function, node);
        if (node->type == CIOPT_NODE_CALL || site.name) _add_call(c, site);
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
    } else if (node->type == CIOPT_NODE_FUNCTION_DECL) {
        _add_prototype(index, node);
    } else if (node->type == CIOPT_NODE_VARIABLE_DECL && node->data.var_decl.name &&
               hashmap_put(index->globals, node->data.var_decl.name, index) != 0) {
        index->failed = true;
    }
}

static void _collect_function(FileIndex *index, EmbeddedFunction *function,
                              CioptVisitor collect)
{
    Collector c = { index, function, false };
    if (function->node->data.func_def.body) collect(function->node->data.func_def.body, &c);
}

static void _add_params(FileIndex *index, EmbeddedFunction *function)
{
    Collector c = { index, function, false };
    const CioptNode *params = function->node->data.func_def.params;
    for (size_t i = 0; params && i < params->data.block.stmts.count; i++)
        _add_flags(&c, params->data.block.stmts.nodes[i]->data.identifier.name,
                   VARIABLE_LOCAL | VARIABLE_FROM_PARAMETER);
}

bool file_index_build(FileIndex *index, CioptNode *program, const AnalysisConfig *config,
                      PatternAnalysis **patterns, size_t count)
{
    memset(index, 0, sizeof(*index));
    index->program = program;
    index->config = config;
    index->patterns = patterns;
    index->by_name = hashmap_create(count * 2);
    index->globals = hashmap_create(0);
    index->noreturns = hashmap_create(0);
    index->expansions = hashmap_create(0);
    index->functions = (EmbeddedFunction *)calloc(count + 1, sizeof(EmbeddedFunction));
    if (!index->by_name || !index->globals || !index->noreturns || !index->expansions ||
        !index->functions || count >= INT_MAX) {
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

static void _free_tree(void *tree)
{
    ciopt_node_free((CioptNode *)tree);
}

void file_index_free(FileIndex *index)
{
    for (size_t i = 0; i < index->count; i++)
        hashmap_free(index->functions[i].variables, NULL);
    free(index->functions);
    free(index->calls);
    hashmap_free(index->by_name, NULL);
    hashmap_free(index->globals, NULL);
    hashmap_free(index->noreturns, NULL);
    hashmap_free(index->expansions, _free_tree);
}

/* The name in f, &f or (type)f, or NULL if that is a variable. */
static const char *_passed_name(const FileIndex *index, const EmbeddedFunction *from,
                                const CioptNode *argument)
{
    const CioptNode *node = without_casts(argument);
    if (node && node->type == CIOPT_NODE_UNARY_OP && node->data.unary_op.op &&
        strcmp(node->data.unary_op.op, "&") == 0)
        node = without_casts(node->data.unary_op.operand);
    else if (node && node->type == CIOPT_NODE_BINARY_OP && node->data.binary_op.op &&
             strcmp(node->data.binary_op.op, "&") == 0)
        node = without_casts(node->data.binary_op.right);   /* (my_type)&f, not known to be a type */
    const char *name = node && node->type == CIOPT_NODE_IDENTIFIER ? node->data.identifier.name : NULL;
    return !name || is_local(from, name) || hashmap_contains(index->globals, name) ? NULL : name;
}

void find_passed_names(const FileIndex *index, const FunctionTaker *takers, size_t count,
                       void (*found)(const char *name, void *ctx), void *ctx)
{
    for (size_t f = 0; f < index->count; f++) {
        const EmbeddedFunction *from = &index->functions[f];
        for (size_t c = 0; c < from->call_count; c++) {
            const CallSite *site = &index->calls[from->first_call + c];
            const CioptNodeList *args = &site->call->data.call.args;
            for (size_t t = 0; site->api && t < count; t++) {
                if (args->count <= takers[t].argument || strcmp(site->api, takers[t].name) != 0)
                    continue;
                const char *name = _passed_name(index, from, args->nodes[takers[t].argument]);
                if (name) found(name, ctx);
            }
        }
    }
}

typedef struct {
    const FileIndex *index;
    void (*found)(int function, void *ctx);
    void *ctx;
} OwnFunctions;

static void _found_name(const char *name, void *ctx)
{
    const OwnFunctions *own = (const OwnFunctions *)ctx;
    for (int i = find_function(own->index, name); i >= 0; i = own->index->functions[i].next_same)
        own->found(i, own->ctx);
}

void find_passed_functions(const FileIndex *index, const FunctionTaker *takers, size_t count,
                           void (*found)(int function, void *ctx), void *ctx)
{
    OwnFunctions own = { index, found, ctx };
    find_passed_names(index, takers, count, _found_name, &own);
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

static Value _constant(const char *name)
{
    static const char *const ones[] = { "pdTRUE", "pdPASS" };
    static const char *const zeros[] = { "pdFALSE", "pdFAIL", "NULL" };
    static const char *const forever[] = { "portMAX_DELAY", "osWaitForever" };
    if (name_in(name, ones, COUNT_OF(ones))) return _known(1);
    if (name_in(name, zeros, COUNT_OF(zeros))) return _known(0);
    if (name_in(name, forever, COUNT_OF(forever))) return _known(0xffffffffLL);
    for (const char *p = name; *p; p++)
        if (islower((unsigned char)*p)) return _undecided(VALUE_UNKNOWN);
    return _undecided(VALUE_UNPROVEN);
}

static bool _is_number(Value value, bool truth)
{
    return value.kind == VALUE_KNOWN && (value.number != 0) == truth;
}

static Value _binary(const char *op, Value a, Value b)
{
    bool known = a.kind == VALUE_KNOWN && b.kind == VALUE_KNOWN;
    bool unproven = a.kind == VALUE_UNPROVEN || b.kind == VALUE_UNPROVEN;
    bool unknown = a.kind == VALUE_UNKNOWN || b.kind == VALUE_UNKNOWN;
    bool is_and = strcmp(op, "&&") == 0;
    if (is_and || strcmp(op, "||") == 0) {
        if (_is_number(a, !is_and) || _is_number(b, !is_and)) return _known(!is_and);
        return known ? _known(is_and) : _undecided(unproven ? VALUE_UNPROVEN : VALUE_UNKNOWN);
    }
    if (known && strcmp(op, "==") == 0) return _known(a.number == b.number);
    if (known && strcmp(op, "!=") == 0) return _known(a.number != b.number);
    return _undecided(unknown ? VALUE_UNKNOWN : VALUE_UNPROVEN);
}

/* pdMS_TO_TICKS(ms), or ms / portTICK_PERIOD_MS */
static const CioptNode *_milliseconds(const CioptNode *node)
{
    static const char *const periods[] = { "portTICK_PERIOD_MS", "portTICK_RATE_MS" };
    if (node->type == CIOPT_NODE_CALL)
        return node->data.call.name && strcmp(node->data.call.name, "pdMS_TO_TICKS") == 0 &&
               node->data.call.args.count == 1 ? node->data.call.args.nodes[0] : NULL;
    if (node->type != CIOPT_NODE_BINARY_OP || !node->data.binary_op.op ||
        strcmp(node->data.binary_op.op, "/") != 0) return NULL;
    const CioptNode *period = without_casts(node->data.binary_op.right);
    return period && period->type == CIOPT_NODE_IDENTIFIER &&
           name_in(period->data.identifier.name, periods, COUNT_OF(periods))
        ? node->data.binary_op.left : NULL;
}

Value evaluate(const EmbeddedFunction *function, const CioptNode *node)
{
    node = without_casts(node);
    if (!node) return _undecided(VALUE_UNKNOWN);
    const CioptNode *milliseconds = _milliseconds(node);
    if (milliseconds) return evaluate(function, milliseconds);
    switch (node->type) {
        case CIOPT_NODE_INT_LITERAL:
            return node->data.int_literal.is_exact ? _known(node->data.int_literal.value)
                                                   : _undecided(VALUE_UNPROVEN);
        case CIOPT_NODE_IDENTIFIER: {
            const char *name = node->data.identifier.name;
            return !name || is_local(function, name) ? _undecided(VALUE_UNKNOWN) : _constant(name);
        }
        case CIOPT_NODE_UNARY_OP: {
            Value value = evaluate(function, node->data.unary_op.operand);
            bool negates = node->data.unary_op.op && strcmp(node->data.unary_op.op, "!") == 0;
            if (negates && value.kind == VALUE_KNOWN) return _known(!value.number);
            return _undecided(value.kind == VALUE_UNKNOWN ? VALUE_UNKNOWN : VALUE_UNPROVEN);
        }
        case CIOPT_NODE_BINARY_OP:
            return _binary(node->data.binary_op.op ? node->data.binary_op.op : "",
                           evaluate(function, node->data.binary_op.left),
                           evaluate(function, node->data.binary_op.right));
        default:
            return _undecided(VALUE_UNKNOWN);
    }
}

void report_finding(FileIndex *index, size_t function, const char *rule, PatternSeverity severity,
                    int lineno, int end_lineno, const char *description,
                    const char *suggestion, const char *call_path)
{
    PatternAnalysis *patterns = index->patterns[function];
    if (!patterns || pattern_analysis_add_embedded(patterns, rule, severity, lineno, end_lineno,
                                                  description, suggestion, call_path) != 0)
        index->failed = true;
}
