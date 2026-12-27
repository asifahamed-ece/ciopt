#include "ts_parser.h"
#include "macro_table.h"
#include "source_cleaner.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <tree_sitter/api.h>

/* Tree-sitter C grammar parser (generated) */
extern const TSLanguage *tree_sitter_c(void);

/* Every later pass recurses over the AST, so bounding its depth here is what
 * keeps deeply nested input from exhausting the stack anywhere. */
#define MAX_AST_DEPTH 1000

/* A name in the source text, not terminated */
typedef struct {
    const char *text;
    uint32_t len;
} Name;

typedef enum {
    BINDING_CONSTANT,           /* a macro or enumerator */
    BINDING_EARLY,              /* the same, from the start of the file to its definition */
    BINDING_UNDEF,              /* hides the macro */
    BINDING_VARIABLE,           /* a parameter or local that may hide a constant */
} BindingKind;

/* What a name stands for from one byte of the source up to another. Where
 * several overlap, the last one to begin counts. */
typedef struct {
    Name name;
    uint32_t begin, end;
    size_t outer;               /* the next binding to try when this has ended */
    BindingKind kind;
    long long value;            /* what the complexity estimate works with */
    long long exact_value;
    bool is_exact;              /* exact_value is known */
} Binding;

typedef struct {
    Name name;
    unsigned kinds;             /* MARK_* */
} Prototype;

#define NO_BINDING SIZE_MAX
#define FILE_SCOPE UINT32_MAX

/* The exact value rarely matters, only that it is fixed. This one is used for
 * constants that are not plain numbers: any small value but 0 and 1 would do. */
#define STAND_IN 2

typedef struct {
    const char *source;
    TsParseInfo info;
    int depth;
    bool in_function;
    SourceMarks marks;
    Binding *bindings;          /* by name, then by begin */
    size_t bindings_count;
    size_t bindings_capacity;
    bool is_argument;           /* converting a whole argument of a call */
    Prototype *prototypes;      /* those that say something about the definition */
    size_t prototypes_count;
    size_t prototypes_capacity;
} Parser;

static CioptNode *_convert(Parser *ps, TSNode node);

/* =========================================================================
 * Small helpers
 * ========================================================================= */

static bool _is(TSNode node, const char *type)
{
    return !ts_node_is_null(node) && strcmp(ts_node_type(node), type) == 0;
}

static TSNode _field(TSNode node, const char *name)
{
    return ts_node_child_by_field_name(node, name, (uint32_t)strlen(name));
}

static char *_text(Parser *ps, TSNode node)
{
    if (ts_node_is_null(node)) return NULL;
    uint32_t start = ts_node_start_byte(node);
    size_t len = ts_node_end_byte(node) - start;
    char *text = (char *)malloc(len + 1);
    if (!text) {
        ps->info.out_of_memory = true;
        return NULL;
    }
    memcpy(text, ps->source + start, len);
    text[len] = '\0';
    return text;
}

static char *_copy(Parser *ps, const char *text)
{
    char *copy = strdup(text);
    if (!copy) ps->info.out_of_memory = true;
    return copy;
}

static bool _is_conditional_group(TSNode node)
{
    return _is(node, "preproc_if") || _is(node, "preproc_ifdef") ||
           _is(node, "preproc_elif") || _is(node, "preproc_elifdef");
}

static Name _name(Parser *ps, TSNode node)
{
    if (ts_node_is_null(node)) return (Name){ NULL, 0 };
    uint32_t start = ts_node_start_byte(node);
    return (Name){ ps->source + start, ts_node_end_byte(node) - start };
}

static int _compare_names(Name a, Name b)
{
    int order = memcmp(a.text, b.text, a.len < b.len ? a.len : b.len);
    return order ? order : (a.len > b.len) - (a.len < b.len);
}

static bool _text_is(Parser *ps, TSNode node, const char *text)
{
    Name name = _name(ps, node);
    return name.text && name.len == strlen(text) && memcmp(name.text, text, name.len) == 0;
}

static CioptNode *_new_node(Parser *ps, CioptNodeType type, TSNode node)
{
    CioptNode *result = ciopt_node_create(type, (int)ts_node_start_point(node).row + 1);
    if (result) {
        result->end_lineno = (int)ts_node_end_point(node).row + 1;
        result->col_offset = (int)ts_node_start_point(node).column;
    } else {
        ps->info.out_of_memory = true;
    }
    return result;
}

/* Convert a named field; a missing field gives NULL. */
static CioptNode *_convert_field(Parser *ps, TSNode node, const char *name)
{
    TSNode child = _field(node, name);
    return ts_node_is_null(child) ? NULL : _convert(ps, child);
}

static void _append(Parser *ps, CioptNodeList *list, CioptNode *node)
{
    if (node && ciopt_node_list_add(list, node) != 0) {
        ciopt_node_free(node);
        ps->info.out_of_memory = true;
    }
}

/* =========================================================================
 * Declarators
 * ========================================================================= */

/* One step from a declarator towards the name in it. */
static TSNode _inner_declarator(TSNode declarator)
{
    TSNode next = _field(declarator, "declarator");
    for (uint32_t i = 0; ts_node_is_null(next) && i < ts_node_named_child_count(declarator); i++) {
        TSNode child = ts_node_named_child(declarator, i);
        if (strstr(ts_node_type(child), "declarator") || _is(child, "identifier"))
            next = child;
    }
    return next;
}

/* Follow pointers, arrays, parentheses and parameter lists down to the name. */
static TSNode _declared_node(TSNode declarator)
{
    while (!ts_node_is_null(declarator) && !_is(declarator, "identifier") &&
           !_is(declarator, "field_identifier"))
        declarator = _inner_declarator(declarator);
    return declarator;
}

static char *_declared_name(Parser *ps, TSNode declarator)
{
    return _text(ps, _declared_node(declarator));
}

/* The innermost function_declarator, which holds the function's own
 * parameters even when it returns a pointer or a function pointer. */
static TSNode _function_declarator(TSNode declarator)
{
    TSNode found = { 0 };
    while (!ts_node_is_null(declarator)) {
        if (_is(declarator, "function_declarator")) found = declarator;
        TSNode next = _field(declarator, "declarator");
        if (ts_node_is_null(next) && _is(declarator, "parenthesized_declarator"))
            next = ts_node_named_child(declarator, 0);
        declarator = next;
    }
    return found;
}

/* The name in a parameter; K&R style parameters are bare identifiers. */
static TSNode _param_node(TSNode param)
{
    return _is(param, "identifier") ? param : _declared_node(_field(param, "declarator"));
}

/* =========================================================================
 * Compile-time constants: `#define SIZE 64` and enumerators
 *
 * Each has a range of the source where it is valid. Parameters and locals are
 * listed as well, because they hide a constant of the same name.
 * ========================================================================= */

static bool _is_upper_name(const char *text, size_t len)
{
    for (size_t i = 0; i < len; i++)
        if (islower((unsigned char)text[i])) return false;
    return len > 0;
}

/* True for text made only of numbers, operators, sizeof and other macros. */
static bool _is_constant_text(const char *text)
{
    if (strstr(text, "->")) return false;      /* a hardware register */
    bool any = false;
    for (const char *p = text; *p;) {
        unsigned char c = (unsigned char)*p;
        if (isdigit(c)) {
            while (isalnum((unsigned char)*p) || *p == '.') p++;
            any = true;
        } else if (isalpha(c) || c == '_') {
            const char *start = p;
            while (isalnum((unsigned char)*p) || *p == '_') p++;
            size_t len = (size_t)(p - start);
            if (!(len == 6 && strncmp(start, "sizeof", 6) == 0) &&
                !_is_upper_name(start, len))
                return false;
            any = true;
        } else if (isspace(c) || strchr("()+-*/%<>&|^~", c)) {
            p++;
        } else {
            return false;
        }
    }
    return any;
}

static void _add_binding(Parser *ps, Binding binding)
{
    if (!binding.name.text) return;
    if (ps->bindings_count == ps->bindings_capacity) {
        size_t capacity = ps->bindings_capacity ? ps->bindings_capacity * 2 : 32;
        Binding *grown = (Binding *)realloc(ps->bindings, capacity * sizeof(Binding));
        if (!grown) { ps->info.out_of_memory = true; return; }
        ps->bindings = grown;
        ps->bindings_capacity = capacity;
    }
    ps->bindings[ps->bindings_count++] = binding;
}

/* A constant for the whole file. Before its definition it is one as well: the
 * definition may be a default for what a header or the command line sets. */
static void _add_file_constant(Parser *ps, Binding binding)
{
    _add_binding(ps, binding);
    binding.kind = BINDING_EARLY;
    binding.begin = binding.end = 0;
    binding.is_exact = false;
    _add_binding(ps, binding);
}

static int _compare_bindings(const void *a, const void *b)
{
    const Binding *x = (const Binding *)a, *y = (const Binding *)b;
    int order = _compare_names(x->name, y->name);
    if (order) return order;
    if (x->begin != y->begin) return x->begin < y->begin ? -1 : 1;
    return (x->value > y->value) - (x->value < y->value);
}

/* The value of a plain number, maybe in parentheses, or else STAND_IN. */
static bool _plain_number(const char *text, long long *value)
{
    while (*text == '(' || isspace((unsigned char)*text)) text++;
    char *end;
    errno = 0;
    *value = strtoll(text, &end, 0);
    bool in_range = errno == 0;
    bool complete = end != text;
    while (*end && (strchr("uUlL)", *end) || isspace((unsigned char)*end))) end++;     /* also \r */
    if (complete && *end == '\0') return in_range;
    *value = STAND_IN;
    return false;
}

static void _collect_macro(Parser *ps, TSNode node)
{
    char *value = _text(ps, _field(node, "value"));
    if (!value) return;
    char *comment = strstr(value, "/*");
    if (!comment) comment = strstr(value, "//");
    if (comment) *comment = '\0';
    if (_is_constant_text(value)) {
        Binding macro = { .name = _name(ps, _field(node, "name")),
                          .begin = ts_node_start_byte(node), .end = FILE_SCOPE };
        macro.is_exact = _plain_number(value, &macro.value);
        macro.exact_value = macro.value;
        _add_file_constant(ps, macro);
    }
    free(value);
}

/* #undef counts up to branch_end, the end of the #if branch it is in. */
static void _collect_undef(Parser *ps, TSNode node, uint32_t branch_end)
{
    Name directive = _name(ps, _field(node, "directive"));
    if (directive.len < 5 || memcmp(directive.text + directive.len - 5, "undef", 5) != 0) return;
    Name name = _name(ps, _field(node, "argument"));
    while (name.len && isspace((unsigned char)*name.text)) { name.text++; name.len--; }
    uint32_t len = 0;
    while (len < name.len && (isalnum((unsigned char)name.text[len]) || name.text[len] == '_')) len++;
    name.len = len;
    if (len > 0)
        _add_binding(ps, (Binding){ .name = name, .begin = ts_node_start_byte(node), .end = branch_end,
                                    .kind = BINDING_UNDEF });
}

/* A name is declared from the end of its declarator to the end of the scope. */
static void _collect_variable(Parser *ps, TSNode declarator, TSNode name, uint32_t scope_end)
{
    if (_is(declarator, "init_declarator")) declarator = _field(declarator, "declarator");
    if (ts_node_is_null(declarator)) return;
    _add_binding(ps, (Binding){ .name = _name(ps, name), .begin = ts_node_end_byte(declarator),
                                .end = scope_end, .kind = BINDING_VARIABLE });
}

static void _collect_params(Parser *ps, TSNode function)
{
    TSNode declarator = _function_declarator(_field(function, "declarator"));
    if (ts_node_is_null(declarator)) return;
    TSNode params = _field(declarator, "parameters");
    if (ts_node_is_null(params)) return;
    for (uint32_t i = 0; i < ts_node_named_child_count(params); i++) {
        TSNode param = ts_node_named_child(params, i);
        _collect_variable(ps, param, _param_node(param), ts_node_end_byte(function));
    }
}

/* The value of the next enumerator without one of its own */
typedef struct {
    long long next;
    bool known;
} EnumCounter;

static void _collect_enumerator(Parser *ps, TSNode node, uint32_t scope_end, EnumCounter *counter)
{
    char *text = _text(ps, _field(node, "value"));
    if (text) counter->known = _plain_number(text, &counter->next);
    free(text);
    Binding binding = { .name = _name(ps, _field(node, "name")), .begin = ts_node_end_byte(node),
                        .end = scope_end, .value = STAND_IN,
                        .exact_value = counter->next, .is_exact = counter->known };
    if (counter->next < LLONG_MAX) counter->next++;
    else counter->known = false;
    if (scope_end == FILE_SCOPE) _add_file_constant(ps, binding);
    else _add_binding(ps, binding);
}

/* Where the code of this branch ends: at the #else or #elif, or the #endif. */
static uint32_t _branch_end(TSNode node)
{
    TSNode alternative = _field(node, "alternative");
    return ts_node_is_null(alternative) ? ts_node_end_byte(node) : ts_node_start_byte(alternative);
}

/* Ends of what surrounds a node */
typedef struct {
    uint32_t scope;
    uint32_t branch;
} Ends;

static void _collect_bindings(Parser *ps, TSNode node, Ends ends, int depth)
{
    if (depth > MAX_AST_DEPTH) return;
    if (_is(node, "preproc_def")) { _collect_macro(ps, node); return; }
    if (_is(node, "preproc_call")) { _collect_undef(ps, node, ends.branch); return; }
    if (_is_conditional_group(node) || _is(node, "preproc_else")) ends.branch = _branch_end(node);
    Ends outer = ends;
    bool is_function = _is(node, "function_definition");
    if (is_function) _collect_params(ps, node);
    if (is_function || _is(node, "compound_statement") || _is(node, "for_statement"))
        ends.scope = ts_node_end_byte(node);
    EnumCounter counter = { 0, _is(node, "enumerator_list") };
    bool declares_locals = ends.scope != FILE_SCOPE && _is(node, "declaration");

    TSTreeCursor cursor = ts_tree_cursor_new(node);
    if (ts_tree_cursor_goto_first_child(&cursor)) {
        do {
            TSNode child = ts_tree_cursor_current_node(&cursor);
            if (!ts_node_is_named(child) || _is(child, "comment")) continue;
            if (_is(child, "enumerator")) {
                _collect_enumerator(ps, child, ends.scope, &counter);
                continue;
            }
            counter.known = false;      /* #if: the enumerators in it may count */
            const char *field = is_function || declares_locals
                ? ts_tree_cursor_current_field_name(&cursor) : NULL;
            if (declares_locals && field && strcmp(field, "declarator") == 0)
                _collect_variable(ps, child, _declared_node(child), ends.scope);
            /* `enum { A } f(void) {}` declares A outside the function */
            bool return_type = is_function && field && strcmp(field, "type") == 0;
            _collect_bindings(ps, child, return_type ? outer : ends, depth + 1);
        } while (ts_tree_cursor_goto_next_sibling(&cursor));
    }
    ts_tree_cursor_delete(&cursor);
}

/* A constant defined with different values has none that is certain. */
static void _check_exact(Binding *all, size_t first, size_t end)
{
    const Binding *seen = NULL;
    bool certain = true;
    for (size_t i = first; i < end; i++) {
        if (all[i].kind != BINDING_CONSTANT || all[i].end != FILE_SCOPE) continue;
        if (!all[i].is_exact || (seen && seen->exact_value != all[i].exact_value)) certain = false;
        seen = &all[i];
    }
    for (size_t i = first; i < end && !certain; i++)
        if (all[i].end == FILE_SCOPE) all[i].is_exact = false;
}

/* Complete the bindings of one name: the early one lasts until the first
 * #define, #undef or enumerator, and outer links each to the one it hides. */
static void _link_bindings(Binding *all, size_t first, size_t end)
{
    size_t event = first;
    while (event < end && (all[event].kind == BINDING_EARLY || all[event].kind == BINDING_VARIABLE ||
                           (all[event].kind == BINDING_CONSTANT && all[event].end != FILE_SCOPE)))
        event++;
    for (size_t i = first; i < end; i++) {
        if (all[i].kind == BINDING_EARLY && event < end) {
            all[i].end = all[event].begin;
            if (all[event].kind == BINDING_CONSTANT) all[i].value = all[event].value;
        }
        size_t outer = i > first ? i - 1 : NO_BINDING;
        while (outer != NO_BINDING && all[outer].end <= all[i].end) outer = all[outer].outer;
        all[i].outer = outer;
    }
}

/* Sort the bindings and keep only names that are a constant somewhere. */
static void _prepare_bindings(Parser *ps)
{
    Binding *all = ps->bindings;
    size_t kept = 0;
    if (ps->bindings_count > 1)
        qsort(all, ps->bindings_count, sizeof(Binding), _compare_bindings);
    for (size_t first = 0, end; first < ps->bindings_count; first = end) {
        bool constant = false;
        for (end = first; end < ps->bindings_count &&
                          _compare_names(all[first].name, all[end].name) == 0; end++)
            constant |= all[end].kind == BINDING_CONSTANT;
        if (!constant) continue;
        size_t count = end - first;
        memmove(all + kept, all + first, count * sizeof(Binding));
        _check_exact(all, kept, kept + count);
        _link_bindings(all, kept, kept + count);
        kept += count;
    }
    ps->bindings_count = kept;
}

/* The constant an identifier stands for, or NULL. */
static const Binding *_find_constant(Parser *ps, TSNode identifier)
{
    Binding key = { .name = _name(ps, identifier), .begin = ts_node_start_byte(identifier),
                    .value = LLONG_MAX };
    size_t low = 0, high = ps->bindings_count;
    while (low < high) {        /* find the first binding after the identifier */
        size_t middle = low + (high - low) / 2;
        if (_compare_bindings(&ps->bindings[middle], &key) <= 0) low = middle + 1;
        else high = middle;
    }
    if (low == 0 || _compare_names(ps->bindings[low - 1].name, key.name) != 0) return NULL;
    const Binding *found = &ps->bindings[low - 1];
    while (found->end <= key.begin) {
        if (found->outer == NO_BINDING) return NULL;
        found = &ps->bindings[found->outer];
    }
    return found->kind == BINDING_CONSTANT || found->kind == BINDING_EARLY ? found : NULL;
}

/* =========================================================================
 * CST to AST conversion
 * ========================================================================= */

/* Nodes that only group others. Their contents belong to the enclosing list,
 * so code inside #ifdef, extern "C" or a syntax error is still analyzed. */
static bool _is_transparent(TSNode node)
{
    static const char *types[] = {
        "preproc_if", "preproc_ifdef", "preproc_else", "preproc_elif",
        "preproc_elifdef", "linkage_specification", "declaration_list", "ERROR",
    };
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        if (_is(node, types[i])) return true;
    return false;
}

static void _append_children(Parser *ps, CioptNodeList *list, TSNode node, int depth);

/* A constant that this file defines, always as 0. The estimate must not use this:
 * a build may define the name otherwise. */
static bool _is_zero(Parser *ps, TSNode condition)
{
    const Binding *constant = _is(condition, "identifier") ? _find_constant(ps, condition) : NULL;
    return constant && constant->is_exact && constant->exact_value == 0;
}

/* Inside a function #if/#else are alternatives, like if/else. Listing them one
 * after the other would make the second look unreachable after a return. */
static CioptNode *_convert_conditional_group(Parser *ps, TSNode node, int depth)
{
    CioptNode *result = _new_node(ps, CIOPT_NODE_IF, node);
    CioptNode *body = _new_node(ps, CIOPT_NODE_BLOCK, node);
    if (!result || !body) {
        ciopt_node_free(result);
        ciopt_node_free(body);
        return NULL;
    }
    result->data.if_stmt.then_body = body;
    result->data.if_stmt.then_is_off = _is_zero(ps, _field(node, "condition"));
    _append_children(ps, &body->data.block.stmts, node, depth + 1);

    TSNode alternative = _field(node, "alternative");
    if (_is_conditional_group(alternative) && depth < MAX_AST_DEPTH) {
        result->data.if_stmt.else_body = _convert_conditional_group(ps, alternative, depth + 1);
    } else if (_is(alternative, "preproc_else")) {
        CioptNode *other = _new_node(ps, CIOPT_NODE_BLOCK, alternative);
        if (other) _append_children(ps, &other->data.block.stmts, alternative, depth + 1);
        result->data.if_stmt.else_body = other;
    }
    return result;
}

static void _append_converted(Parser *ps, CioptNodeList *list, TSNode child, int depth)
{
    if (ps->in_function && _is_conditional_group(child)) {
        _append(ps, list, _convert_conditional_group(ps, child, depth));
        return;
    }
    if (_is_transparent(child)) _append_children(ps, list, child, depth + 1);
    else _append(ps, list, _convert(ps, child));
}

static void _append_children(Parser *ps, CioptNodeList *list, TSNode node, int depth)
{
    if (depth > MAX_AST_DEPTH) return;
    bool disabled = false;
    if (_is(node, "preproc_if")) {
        char *condition = _text(ps, _field(node, "condition"));
        disabled = condition && strcmp(condition, "0") == 0;
        free(condition);
    }

    TSTreeCursor cursor = ts_tree_cursor_new(node);
    if (ts_tree_cursor_goto_first_child(&cursor)) {
        do {
            TSNode child = ts_tree_cursor_current_node(&cursor);
            if (!ts_node_is_named(child)) continue;
            const char *field = ts_tree_cursor_current_field_name(&cursor);
            if (field && (strcmp(field, "condition") == 0 || strcmp(field, "name") == 0 ||
                          strcmp(field, "value") == 0))
                continue;
            bool alternative = field && strcmp(field, "alternative") == 0;
            if (alternative && ps->in_function) continue;   /* handled by the caller */
            if (disabled && !alternative) continue;
            _append_converted(ps, list, child, depth);
        } while (ts_tree_cursor_goto_next_sibling(&cursor));
    }
    ts_tree_cursor_delete(&cursor);
}

static CioptNode *_convert_params(Parser *ps, TSNode declarator)
{
    TSNode function = _function_declarator(declarator);
    if (ts_node_is_null(function)) return NULL;
    TSNode params = _field(function, "parameters");
    if (ts_node_is_null(params)) return NULL;

    CioptNode *list = _new_node(ps, CIOPT_NODE_PARAM_LIST, params);
    if (!list) return NULL;
    for (uint32_t i = 0; i < ts_node_named_child_count(params); i++) {
        TSNode param = ts_node_named_child(params, i);
        char *name = _text(ps, _param_node(param));
        if (!name) continue;
        CioptNode *id = _new_node(ps, CIOPT_NODE_IDENTIFIER, param);
        if (id) id->data.identifier.name = name;
        else free(name);
        _append(ps, &list->data.block.stmts, id);
    }
    return list;
}

/* _Noreturn, noreturn, [[noreturn]] and __declspec(noreturn) */
static bool _says_noreturn(Parser *ps, TSNode part)
{
    if (_is(part, "type_qualifier"))
        return _text_is(ps, part, "_Noreturn") || _text_is(ps, part, "noreturn");
    if (_is(part, "ms_declspec_modifier")) return _text_is(ps, ts_node_named_child(part, 0), "noreturn");
    if (!_is(part, "attribute_declaration")) return false;
    for (uint32_t i = 0; i < ts_node_named_child_count(part); i++)
        if (_text_is(ps, _field(ts_node_named_child(part, i), "name"), "noreturn")) return true;
    return false;
}

/* MARK_* kinds said by one part of a declaration before its declarator. The
 * mark of a blanked annotation is at the start of the part that follows it. */
static unsigned _specifier_kinds(Parser *ps, TSNode part)
{
    uint32_t start = ts_node_start_byte(part);
    unsigned kinds = source_marks_between(&ps->marks, start, start);
    if (_is(part, "type_qualifier") && _text_is(ps, part, "volatile")) kinds |= MARK_VOLATILE;
    if (_is(part, "storage_class_specifier") && _text_is(ps, part, "static")) kinds |= MARK_STATIC;
    if (_is(part, "storage_class_specifier") && _text_is(ps, part, "extern")) kinds |= MARK_EXTERN;
    if (_says_noreturn(ps, part)) kinds |= MARK_NORETURN;
    if (_is(part, "sized_type_specifier"))      /* unsigned volatile int */
        for (uint32_t i = 0; i < ts_node_child_count(part); i++)
            kinds |= _specifier_kinds(ps, ts_node_child(part, i));
    return kinds;
}

/* Marks of annotations after the parameters of a function. */
static unsigned _trailing_kinds(Parser *ps, TSNode declarator, TSNode next)
{
    TSNode function = _function_declarator(declarator);
    if (ts_node_is_null(next) || ts_node_is_null(declarator)) return 0;
    uint32_t start = ts_node_end_byte(ts_node_is_null(function) ? declarator
                                                                : _field(function, "parameters"));
    return source_marks_between(&ps->marks, start, ts_node_start_byte(next));
}

/* A pointer is volatile when the qualifier follows its own `*`, anything else
 * when it is among the specifiers. */
static bool _is_volatile(Parser *ps, TSNode declarator, unsigned specifiers)
{
    TSNode pointer = { 0 };
    for (; !ts_node_is_null(declarator); declarator = _inner_declarator(declarator))
        if (_is(declarator, "pointer_declarator")) pointer = declarator;
    if (ts_node_is_null(pointer)) return specifiers & MARK_VOLATILE;
    TSNode inner = _inner_declarator(pointer);
    if (ts_node_is_null(inner)) return false;
    for (uint32_t i = 0; i < ts_node_named_child_count(pointer); i++) {
        TSNode child = ts_node_named_child(pointer, i);
        if (_is(child, "type_qualifier") && _text_is(ps, child, "volatile")) return true;
    }
    return source_marks_between(&ps->marks, ts_node_start_byte(pointer) + 1,
                                ts_node_start_byte(inner)) & MARK_VOLATILE;
}

/* A single number whose type says all there is to know about it. Any other
 * typedef may contain volatile, and _Atomic needs no volatile. */
static bool _is_plain_number(Parser *ps, TSNode declaration, TSNode declarator)
{
    static const char *const names[] = { "BaseType_t", "UBaseType_t", "TickType_t", "_Bool" };
    if (_is(declarator, "init_declarator")) declarator = _field(declarator, "declarator");
    if (!_is(declarator, "identifier") || ts_node_has_error(declaration)) return false;
    for (uint32_t i = 0; i < ts_node_named_child_count(declaration); i++) {
        TSNode part = ts_node_named_child(declaration, i);
        if (_is(part, "type_qualifier") && _text_is(ps, part, "_Atomic")) return false;
    }
    TSNode type = _field(declaration, "type");
    if (_is(type, "primitive_type")) return true;
    if (_is(type, "sized_type_specifier")) {    /* `unsigned int`, not `unsigned my_type` */
        TSNode base = _field(type, "type");
        return ts_node_is_null(base) || _is(base, "primitive_type");
    }
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (_text_is(ps, type, names[i])) return true;
    return false;
}

static void _add_prototype(Parser *ps, Name name, unsigned kinds)
{
    if (!name.text || !kinds) return;
    if (ps->prototypes_count == ps->prototypes_capacity) {
        size_t capacity = ps->prototypes_capacity ? ps->prototypes_capacity * 2 : 8;
        Prototype *grown = (Prototype *)realloc(ps->prototypes, capacity * sizeof(Prototype));
        if (!grown) { ps->info.out_of_memory = true; return; }
        ps->prototypes = grown;
        ps->prototypes_capacity = capacity;
    }
    ps->prototypes[ps->prototypes_count++] = (Prototype){ name, kinds };
}

static int _compare_prototypes(const void *a, const void *b)
{
    return _compare_names(((const Prototype *)a)->name, ((const Prototype *)b)->name);
}

/* Sort the prototypes and combine those of the same function. */
static void _merge_prototypes(Parser *ps)
{
    Prototype *all = ps->prototypes;
    size_t kept = 0;
    qsort(all, ps->prototypes_count, sizeof(Prototype), _compare_prototypes);
    for (size_t i = 0; i < ps->prototypes_count; i++) {
        if (kept > 0 && _compare_prototypes(&all[kept - 1], &all[i]) == 0) all[kept - 1].kinds |= all[i].kinds;
        else all[kept++] = all[i];
    }
    ps->prototypes_count = kept;
}

static void _set_function_kinds(CioptNode *function, unsigned kinds)
{
    if (kinds & MARK_STATIC) function->data.func_def.is_static = true;
    if (kinds & MARK_ISR) function->data.func_def.is_isr = true;
    if (kinds & MARK_NORETURN) function->data.func_def.is_noreturn = true;
}

/* What a prototype says holds for the definition too. */
static void _apply_prototypes(Parser *ps, CioptNode *program)
{
    if (!program || ps->prototypes_count == 0) return;
    _merge_prototypes(ps);
    for (size_t i = 0; i < program->data.block.stmts.count; i++) {
        CioptNode *node = program->data.block.stmts.nodes[i];
        if (node->type != CIOPT_NODE_FUNCTION_DEF) continue;
        const char *name = node->data.func_def.name;
        Prototype key = { { name, (uint32_t)strlen(name) }, 0 };
        const Prototype *found = (const Prototype *)bsearch(&key, ps->prototypes, ps->prototypes_count,
                                                            sizeof(Prototype), _compare_prototypes);
        if (found) _set_function_kinds(node, found->kinds);
    }
}

static unsigned _function_kinds(Parser *ps, TSNode node)
{
    TSNode declarator = _field(node, "declarator");
    unsigned kinds = _trailing_kinds(ps, declarator, _field(node, "body"));
    for (uint32_t i = 0; i < ts_node_child_count(node); i++) {
        TSNode part = ts_node_child(node, i);
        kinds |= _specifier_kinds(ps, part);
        if (ts_node_eq(part, declarator)) break;
    }
    return kinds;
}

static CioptNode *_convert_function(Parser *ps, TSNode node)
{
    CioptNode *func = _new_node(ps, CIOPT_NODE_FUNCTION_DEF, node);
    if (!func) return NULL;
    TSNode declarator = _field(node, "declarator");
    func->data.func_def.name = _declared_name(ps, declarator);
    if (!func->data.func_def.name) func->data.func_def.name = _copy(ps, "<anonymous>");
    if (!func->data.func_def.name) {
        ciopt_node_free(func);
        return NULL;
    }
    func->data.func_def.params = _convert_params(ps, declarator);
    func->data.func_def.has_syntax_error = ts_node_has_error(node);
    _set_function_kinds(func, _function_kinds(ps, node));
    bool outer = ps->in_function;
    ps->in_function = true;
    func->data.func_def.body = _convert_field(ps, node, "body");
    ps->in_function = outer;
    return func;
}

/* Called at the `,` or `;` after a prototype, the last of the declarations. */
static void _finish_prototype(Parser *ps, TSNode declarator, CioptNodeList *declarations, unsigned kinds)
{
    _add_prototype(ps, _name(ps, _declared_node(declarator)), kinds);
    CioptNode *last = declarations->count ? declarations->nodes[declarations->count - 1] : NULL;
    if (last && last->type == CIOPT_NODE_FUNCTION_DECL)
        last->data.func_decl.is_noreturn = kinds & MARK_NORETURN;
}

/* `int i = 0, *p, a[4];` gives one VARIABLE_DECL per name, grouped in a COMMA
 * node when there are several. */
static CioptNode *_convert_declaration(Parser *ps, TSNode node)
{
    CioptNode *group = _new_node(ps, CIOPT_NODE_COMMA, node);
    if (!group) return NULL;
    unsigned specifiers = 0;
    bool in_specifiers = true;
    TSNode prototype = { 0 };       /* the function before the current `,` or `;` */
    TSTreeCursor cursor = ts_tree_cursor_new(node);
    if (ts_tree_cursor_goto_first_child(&cursor)) {
        do {
            const char *field = ts_tree_cursor_current_field_name(&cursor);
            TSNode declarator = ts_tree_cursor_current_node(&cursor);
            if (in_specifiers) specifiers |= _specifier_kinds(ps, declarator);
            if (!ts_node_is_null(prototype))
                _finish_prototype(ps, prototype, &group->data.comma.exprs,
                                  specifiers | _trailing_kinds(ps, prototype, declarator));
            prototype = (TSNode){ 0 };
            if (!field || strcmp(field, "declarator") != 0) continue;
            in_specifiers = false;
            bool has_init = _is(declarator, "init_declarator");
            TSNode function = _function_declarator(declarator);
            bool is_function = !has_init && !ts_node_is_null(function) &&
                               _is(_field(function, "declarator"), "identifier");
            CioptNode *decl = _new_node(ps, is_function ? CIOPT_NODE_FUNCTION_DECL
                                                    : CIOPT_NODE_VARIABLE_DECL, declarator);
            if (!decl) continue;
            char *name = _declared_name(ps, declarator);
            if (is_function) {
                decl->data.func_decl.name = name;
                prototype = declarator;
            } else {
                decl->data.var_decl.name = name;
                decl->data.var_decl.is_static = specifiers & MARK_STATIC;
                decl->data.var_decl.is_extern = specifiers & MARK_EXTERN;
                decl->data.var_decl.is_volatile = _is_volatile(ps, declarator, specifiers);
                decl->data.var_decl.is_plain_number = _is_plain_number(ps, node, declarator);
                if (has_init) decl->data.var_decl.init = _convert_field(ps, declarator, "value");
            }
            _append(ps, &group->data.comma.exprs, decl);
        } while (ts_tree_cursor_goto_next_sibling(&cursor));
    }
    ts_tree_cursor_delete(&cursor);

    CioptNodeList *list = &group->data.comma.exprs;
    if (list->count == 1) {
        CioptNode *only = list->nodes[0];
        list->count = 0;
        ciopt_node_free(group);
        return only;
    }
    if (list->count == 0) {
        ciopt_node_free(group);
        return NULL;
    }
    return group;
}

/* A node whose children all go into one list: blocks and expression groups. */
static CioptNode *_convert_group(Parser *ps, TSNode node, CioptNodeType type)
{
    CioptNode *group = _new_node(ps, type, node);
    if (group)
        _append_children(ps, type == CIOPT_NODE_COMMA ? &group->data.comma.exprs
                                                      : &group->data.block.stmts, node, 0);
    return group;
}

static CioptNode *_convert_first_child(Parser *ps, TSNode node)
{
    for (uint32_t i = 0; i < ts_node_named_child_count(node); i++) {
        CioptNode *child = _convert(ps, ts_node_named_child(node, i));
        if (child) return child;
    }
    return NULL;
}

static CioptNode *_convert_case(Parser *ps, TSNode node)
{
    CioptNode *result = _new_node(ps, CIOPT_NODE_CASE, node);
    if (!result) return NULL;
    result->data.case_stmt.value = _convert_field(ps, node, "value");
    /* _append_children skips the "value" field, leaving the statements */
    result->data.case_stmt.body = _convert_group(ps, node, CIOPT_NODE_BLOCK);
    return result;
}

static CioptNode *_int_node(Parser *ps, TSNode node, long long value, bool is_exact)
{
    CioptNode *result = _new_node(ps, CIOPT_NODE_INT_LITERAL, node);
    if (result) {
        result->data.int_literal.value = value;
        result->data.int_literal.is_exact = is_exact;
    }
    return result;
}

static CioptNode *_convert_number(Parser *ps, TSNode node)
{
    char *text = _text(ps, node);
    if (!text) return NULL;
    bool hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    bool is_float = strpbrk(text, hex ? ".pP" : ".eE") != NULL;
    CioptNode *result;
    if (is_float) {
        result = _new_node(ps, CIOPT_NODE_FLOAT_LITERAL, node);
        if (result) result->data.float_literal.value = strtod(text, NULL);
    } else {
        long long value;
        bool is_exact = _plain_number(text, &value);
        result = _int_node(ps, node, strtoll(text, NULL, 0), is_exact);
    }
    free(text);
    return result;
}

static CioptNode *_convert_identifier(Parser *ps, TSNode node)
{
    const Binding *constant = _find_constant(ps, node);
    if (constant) {
        /* The estimate looks at values anywhere but in arguments. Elsewhere an
         * enumerator keeps the stand-in, so that `if (OFF)` is not dead code. */
        bool exact = constant->is_exact && ps->is_argument;
        long long value = exact ? constant->exact_value : constant->value;
        return _int_node(ps, node, value, constant->is_exact && value == constant->exact_value);
    }
    char *name = _text(ps, node);
    if (!name) return NULL;
    CioptNode *result = _new_node(ps, CIOPT_NODE_IDENTIFIER, node);
    if (result) result->data.identifier.name = name;
    else free(name);
    return result;
}

static CioptNode *_convert_call(Parser *ps, TSNode node)
{
    CioptNode *call = _new_node(ps, CIOPT_NODE_CALL, node);
    if (!call) return NULL;
    TSNode function = _field(node, "function");
    while (_is(function, "parenthesized_expression") && ts_node_named_child_count(function) == 1)
        function = ts_node_named_child(function, 0);
    call->data.call.name = _text(ps, function);
    if (!_is(function, "identifier") && !ts_node_is_null(function))
        call->data.call.callee = _convert(ps, function);
    TSNode args = _field(node, "arguments");
    ps->is_argument = true;     /* _convert restores it */
    if (!ts_node_is_null(args)) _append_children(ps, &call->data.call.args, args, 0);
    return call;
}

static CioptNode *_convert_unary(Parser *ps, TSNode node)
{
    CioptNode *result = _new_node(ps, CIOPT_NODE_UNARY_OP, node);
    if (!result) return NULL;
    TSNode op = _field(node, "operator");
    TSNode argument = _field(node, "argument");
    result->data.unary_op.op = _text(ps, op);
    result->data.unary_op.prefix = ts_node_is_null(argument) ||
        ts_node_start_byte(op) < ts_node_start_byte(argument);
    result->data.unary_op.operand = _convert_field(ps, node, "argument");
    return result;
}

static CioptNode *_convert_kind(Parser *ps, TSNode node)
{
    CioptNode *r;

    if (_is(node, "comment")) return NULL;

    /* Declarations */
    if (_is(node, "function_definition")) return _convert_function(ps, node);
    if (_is(node, "declaration")) return _convert_declaration(ps, node);

    /* Statements */
    if (_is(node, "compound_statement") || _is(node, "attributed_statement"))
        return _convert_group(ps, node, CIOPT_NODE_BLOCK);
    if (_is(node, "expression_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_EXPR_STMT, node)))
            r->data.expr_stmt.expr = _convert_first_child(ps, node);
        return r;
    }
    if (_is(node, "if_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_IF, node))) {
            r->data.if_stmt.condition = _convert_field(ps, node, "condition");
            r->data.if_stmt.then_body = _convert_field(ps, node, "consequence");
            r->data.if_stmt.else_body = _convert_field(ps, node, "alternative");
        }
        return r;
    }
    if (_is(node, "for_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_FOR, node))) {
            r->data.for_loop.init = _convert_field(ps, node, "initializer");
            r->data.for_loop.condition = _convert_field(ps, node, "condition");
            r->data.for_loop.update = _convert_field(ps, node, "update");
            r->data.for_loop.body = _convert_field(ps, node, "body");
        }
        return r;
    }
    if (_is(node, "while_statement") || _is(node, "do_statement")) {
        r = _new_node(ps, _is(node, "do_statement") ? CIOPT_NODE_DO_WHILE : CIOPT_NODE_WHILE, node);
        if (r) {
            r->data.loop.condition = _convert_field(ps, node, "condition");
            r->data.loop.body = _convert_field(ps, node, "body");
        }
        return r;
    }
    if (_is(node, "switch_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_SWITCH, node))) {
            r->data.switch_stmt.value = _convert_field(ps, node, "condition");
            r->data.switch_stmt.body = _convert_field(ps, node, "body");
        }
        return r;
    }
    if (_is(node, "case_statement")) return _convert_case(ps, node);
    if (_is(node, "return_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_RETURN, node)))
            r->data.return_stmt.value = _convert_first_child(ps, node);
        return r;
    }
    if (_is(node, "break_statement")) return _new_node(ps, CIOPT_NODE_BREAK, node);
    if (_is(node, "continue_statement")) return _new_node(ps, CIOPT_NODE_CONTINUE, node);
    if (_is(node, "goto_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_GOTO, node)))
            r->data.goto_stmt.name = _text(ps, _field(node, "label"));
        return r;
    }
    if (_is(node, "labeled_statement")) {
        if ((r = _new_node(ps, CIOPT_NODE_LABEL, node))) {
            r->data.label.name = _text(ps, _field(node, "label"));
            r->data.label.body = _convert_first_child(ps, node);
        }
        return r;
    }

    /* Expressions */
    if (_is(node, "identifier")) return _convert_identifier(ps, node);
    if (_is(node, "number_literal")) return _convert_number(ps, node);
    if (_is(node, "true")) return _int_node(ps, node, 1, true);
    if (_is(node, "false")) return _int_node(ps, node, 0, true);
    if (_is(node, "null")) {
        if ((r = _new_node(ps, CIOPT_NODE_IDENTIFIER, node)))
            r->data.identifier.name = _copy(ps, "NULL");
        return r;
    }
    if (_is(node, "char_literal")) return _new_node(ps, CIOPT_NODE_CHAR_LITERAL, node);
    if (_is(node, "string_literal") || _is(node, "concatenated_string")) {
        if ((r = _new_node(ps, CIOPT_NODE_STRING_LITERAL, node)))
            r->data.string_literal.value = _text(ps, node);
        return r;
    }
    /* The operand of sizeof is not evaluated, so it is not converted */
    if (_is(node, "sizeof_expression") || _is(node, "offsetof_expression") ||
        _is(node, "alignof_expression"))
        return _new_node(ps, CIOPT_NODE_SIZEOF, node);
    if (_is(node, "binary_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_BINARY_OP, node))) {
            r->data.binary_op.op = _text(ps, _field(node, "operator"));
            r->data.binary_op.left = _convert_field(ps, node, "left");
            r->data.binary_op.right = _convert_field(ps, node, "right");
        }
        return r;
    }
    if (_is(node, "assignment_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_ASSIGNMENT, node))) {
            r->data.assignment.op = _text(ps, _field(node, "operator"));
            r->data.assignment.target = _convert_field(ps, node, "left");
            r->data.assignment.value = _convert_field(ps, node, "right");
        }
        return r;
    }
    if (_is(node, "update_expression") || _is(node, "unary_expression") ||
        _is(node, "pointer_expression"))
        return _convert_unary(ps, node);
    if (_is(node, "call_expression")) return _convert_call(ps, node);
    if (_is(node, "subscript_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_SUBSCRIPT, node))) {
            r->data.subscript.object = _convert_field(ps, node, "argument");
            r->data.subscript.index = _convert_field(ps, node, "index");
        }
        return r;
    }
    if (_is(node, "field_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_MEMBER_ACCESS, node))) {
            r->data.member_access.object = _convert_field(ps, node, "argument");
            r->data.member_access.member = _text(ps, _field(node, "field"));
            r->data.member_access.arrow = _is(_field(node, "operator"), "->");
        }
        return r;
    }
    if (_is(node, "conditional_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_TERNARY, node))) {
            r->data.ternary.condition = _convert_field(ps, node, "condition");
            r->data.ternary.then_expr = _convert_field(ps, node, "consequence");
            r->data.ternary.else_expr = _convert_field(ps, node, "alternative");
        }
        return r;
    }
    if (_is(node, "cast_expression")) {
        if ((r = _new_node(ps, CIOPT_NODE_CAST, node)))
            r->data.cast.expr = _convert_field(ps, node, "value");
        return r;
    }
    if (_is(node, "gnu_asm_expression")) return _new_node(ps, CIOPT_NODE_ASM, node);
    if (_is(node, "comma_expression") || _is(node, "initializer_list"))
        return _convert_group(ps, node, CIOPT_NODE_COMMA);
    if (_is(node, "initializer_pair") || _is(node, "compound_literal_expression"))
        return _convert_field(ps, node, "value");

    /* Wrappers: the interesting part is the first thing inside */
    if (_is(node, "parenthesized_expression") || _is(node, "else_clause"))
        return _convert_first_child(ps, node);

    return NULL;    /* types, comments, preprocessor lines */
}

static CioptNode *_convert(Parser *ps, TSNode node)
{
    if (ps->depth >= MAX_AST_DEPTH) {
        if (!ps->info.too_deep_line)
            ps->info.too_deep_line = (int)ts_node_start_point(node).row + 1;
        return NULL;
    }
    bool was_argument = ps->is_argument;
    if (!_is(node, "identifier") && !_is(node, "parenthesized_expression") && !_is(node, "cast_expression"))
        ps->is_argument = false;
    ps->depth++;
    CioptNode *result = _convert_kind(ps, node);
    ps->depth--;
    ps->is_argument = was_argument;
    return result;
}

/* Line of the first syntax error, or 0. Follows only the branch that has it. */
static int _first_error_line(TSNode node)
{
    while (ts_node_has_error(node)) {
        if (ts_node_is_error(node) || ts_node_is_missing(node)) break;
        uint32_t count = ts_node_child_count(node);
        TSNode next = { 0 };
        for (uint32_t i = 0; i < count && ts_node_is_null(next); i++) {
            TSNode child = ts_node_child(node, i);
            if (ts_node_has_error(child) || ts_node_is_missing(child)) next = child;
        }
        if (ts_node_is_null(next)) break;
        node = next;
    }
    return (int)ts_node_start_point(node).row + 1;
}

CioptNode *ts_parse_c_buffer(const char *source, size_t length, TsParseInfo *info)
{
    if (info) memset(info, 0, sizeof(*info));
    if (!source || length > UINT32_MAX) return NULL;

    char *cleaned = (char *)malloc(length + 1);
    TSParser *parser = cleaned ? ts_parser_new() : NULL;
    if (!parser) {
        free(cleaned);
        return NULL;
    }
    memcpy(cleaned, source, length);
    cleaned[length] = '\0';
    Parser ps = { .source = cleaned };
    source_clean(cleaned, length, &ps.marks);
    ps.info.out_of_memory = ps.marks.failed;
    source = cleaned;
    TSTree *tree = ts_parser_set_language(parser, tree_sitter_c())
        ? ts_parser_parse_string(parser, NULL, source, (uint32_t)length) : NULL;
    CioptNode *program = NULL;
    if (tree) {
        TSNode root = ts_tree_root_node(tree);
        if (ts_node_has_error(root)) ps.info.first_error_line = _first_error_line(root);
        _collect_bindings(&ps, root, (Ends){ FILE_SCOPE, FILE_SCOPE }, 0);
        _prepare_bindings(&ps);

        program = _convert_group(&ps, root, CIOPT_NODE_PROGRAM);
        _apply_prototypes(&ps, program);
        if (program && !collect_macros(cleaned, length, program)) ps.info.out_of_memory = true;
        if (info) *info = ps.info;
        ts_tree_delete(tree);
    }
    free(ps.bindings);
    free(ps.prototypes);
    source_marks_free(&ps.marks);
    ts_parser_delete(parser);
    free(cleaned);
    return program;
}

CioptNode *ts_parse_c(const char *source, const char *filename)
{
    (void)filename;
    return source ? ts_parse_c_buffer(source, strlen(source), NULL) : NULL;
}

/* Get the Tree-sitter C language definition */
const void *ts_c_language(void)
{
    return tree_sitter_c();
}
