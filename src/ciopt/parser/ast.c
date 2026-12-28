#include "ast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *_type_strings[] = {
    "program", "function_def", "function_decl", "variable_decl", "struct_decl",
    "typedef",
    "block", "if", "switch", "case", "for", "while", "do_while",
    "break", "continue", "return", "goto", "label", "expr_stmt",
    "binary_op", "unary_op", "call", "identifier",
    "int_literal", "float_literal", "string_literal", "char_literal",
    "subscript", "member_access", "assignment", "ternary",
    "sizeof", "cast", "comma", "asm",
    "array_decl", "pointer_decl", "init_list", "param_list",
    "null"
};

CioptNode *ciopt_node_create(CioptNodeType type, int lineno)
{
    CioptNode *node = (CioptNode *)calloc(1, sizeof(CioptNode));
    if (!node) return NULL;

    node->type = type;
    node->lineno = lineno;
    node->end_lineno = lineno;
    node->col_offset = 0;
    return node;
}

int ciopt_node_list_add(CioptNodeList *list, CioptNode *node)
{
    if (!list || !node) return -1;

    if (list->count >= list->capacity) {
        size_t new_cap = list->capacity ? list->capacity * 2 : 8;
        CioptNode **new_nodes = (CioptNode **)realloc(list->nodes, new_cap * sizeof(CioptNode *));
        if (!new_nodes) return -1;
        list->nodes = new_nodes;
        list->capacity = new_cap;
    }

    list->nodes[list->count++] = node;
    return 0;
}

static void _free_string_fields(CioptNode *node)
{
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            free(node->data.func_def.name);
            break;
        case CIOPT_NODE_FUNCTION_DECL:
            free(node->data.func_decl.name);
            break;
        case CIOPT_NODE_VARIABLE_DECL:
            free(node->data.var_decl.name);
            break;
        case CIOPT_NODE_STRUCT_DECL:
            free(node->data.struct_decl.name);
            break;
        case CIOPT_NODE_GOTO:
            free(node->data.goto_stmt.name);
            break;
        case CIOPT_NODE_LABEL:
            free(node->data.label.name);
            break;
        case CIOPT_NODE_CALL:
            free(node->data.call.name);
            break;
        case CIOPT_NODE_IDENTIFIER:
            free(node->data.identifier.name);
            break;
        case CIOPT_NODE_STRING_LITERAL:
            free(node->data.string_literal.value);
            break;
        case CIOPT_NODE_MEMBER_ACCESS:
            free(node->data.member_access.member);
            break;
        case CIOPT_NODE_BINARY_OP:
            free((char *)node->data.binary_op.op);
            break;
        case CIOPT_NODE_ASSIGNMENT:
            free((char *)node->data.assignment.op);
            break;
        case CIOPT_NODE_UNARY_OP:
            free((char *)node->data.unary_op.op);
            break;
        default:
            break;
    }
}

static CioptNodeList *_child_list(CioptNode *node)
{
    switch (node->type) {
        case CIOPT_NODE_PROGRAM:
        case CIOPT_NODE_BLOCK:
        case CIOPT_NODE_PARAM_LIST:  return &node->data.block.stmts;
        case CIOPT_NODE_STRUCT_DECL: return &node->data.struct_decl.members;
        case CIOPT_NODE_CALL:        return &node->data.call.args;
        case CIOPT_NODE_COMMA:       return &node->data.comma.exprs;
        default:                     return NULL;
    }
}

void ciopt_node_visit_children(const CioptNode *node, CioptVisitor visit, void *ctx)
{
    if (!node || !visit) return;

    CioptNode *child[4] = { NULL, NULL, NULL, NULL };
    switch (node->type) {
        case CIOPT_NODE_FUNCTION_DEF:
            child[0] = node->data.func_def.return_type;
            child[1] = node->data.func_def.params;
            child[2] = node->data.func_def.body;
            break;
        case CIOPT_NODE_FUNCTION_DECL:
            child[0] = node->data.func_decl.params;
            child[1] = node->data.func_decl.body;
            break;
        case CIOPT_NODE_VARIABLE_DECL:
            child[0] = node->data.var_decl.type;
            child[1] = node->data.var_decl.init;
            break;
        case CIOPT_NODE_IF:
            child[0] = node->data.if_stmt.condition;
            child[1] = node->data.if_stmt.then_body;
            child[2] = node->data.if_stmt.else_body;
            break;
        case CIOPT_NODE_SWITCH:
            child[0] = node->data.switch_stmt.value;
            child[1] = node->data.switch_stmt.body;
            break;
        case CIOPT_NODE_CASE:
            child[0] = node->data.case_stmt.value;
            child[1] = node->data.case_stmt.body;
            break;
        case CIOPT_NODE_LABEL:
            child[0] = node->data.label.body;
            break;
        case CIOPT_NODE_FOR:
            child[0] = node->data.for_loop.init;
            child[1] = node->data.for_loop.condition;
            child[2] = node->data.for_loop.body;
            child[3] = node->data.for_loop.update;
            break;
        case CIOPT_NODE_WHILE:
            child[0] = node->data.loop.condition;
            child[1] = node->data.loop.body;
            break;
        case CIOPT_NODE_DO_WHILE:
            child[0] = node->data.loop.body;
            child[1] = node->data.loop.condition;
            break;
        case CIOPT_NODE_RETURN:
            child[0] = node->data.return_stmt.value;
            break;
        case CIOPT_NODE_EXPR_STMT:
            child[0] = node->data.expr_stmt.expr;
            break;
        case CIOPT_NODE_BINARY_OP:
            child[0] = node->data.binary_op.left;
            child[1] = node->data.binary_op.right;
            break;
        case CIOPT_NODE_UNARY_OP:
            child[0] = node->data.unary_op.operand;
            break;
        case CIOPT_NODE_CALL:
            child[0] = node->data.call.callee;
            break;
        case CIOPT_NODE_SUBSCRIPT:
            child[0] = node->data.subscript.object;
            child[1] = node->data.subscript.index;
            break;
        case CIOPT_NODE_MEMBER_ACCESS:
            child[0] = node->data.member_access.object;
            break;
        case CIOPT_NODE_ASSIGNMENT:
            child[0] = node->data.assignment.target;
            child[1] = node->data.assignment.value;
            break;
        case CIOPT_NODE_TERNARY:
            child[0] = node->data.ternary.condition;
            child[1] = node->data.ternary.then_expr;
            child[2] = node->data.ternary.else_expr;
            break;
        case CIOPT_NODE_CAST:
            child[0] = node->data.cast.type;
            child[1] = node->data.cast.expr;
            break;
        default:
            break;
    }
    for (size_t i = 0; i < 4; i++)
        if (child[i]) visit(child[i], ctx);

    const CioptNodeList *list = _child_list((CioptNode *)node);
    for (size_t i = 0; list && i < list->count; i++)
        if (list->nodes[i]) visit(list->nodes[i], ctx);
}

const CioptMacro *ciopt_find_macro(const CioptNode *program, const char *name)
{
    if (!program || program->type != CIOPT_NODE_PROGRAM || !name) return NULL;
    const CioptMacro *macros = program->data.program.macros;
    size_t low = 0, high = program->data.program.macros_count;
    while (low < high) {        /* find the first macro after that name */
        size_t middle = low + (high - low) / 2;
        if (strcmp(macros[middle].name, name) <= 0) low = middle + 1;
        else high = middle;
    }
    return low > 0 && strcmp(macros[low - 1].name, name) == 0 ? &macros[low - 1] : NULL;
}

static void _free_macros(CioptNode *program)
{
    for (size_t i = 0; i < program->data.program.macros_count; i++) {
        free(program->data.program.macros[i].name);
        free(program->data.program.macros[i].params);
        free(program->data.program.macros[i].body);
    }
    free(program->data.program.macros);
}

static void _free_visitor(CioptNode *child, void *ctx)
{
    (void)ctx;
    ciopt_node_free(child);
}

void ciopt_node_free(CioptNode *node)
{
    if (!node) return;
    ciopt_node_visit_children(node, _free_visitor, NULL);
    CioptNodeList *list = _child_list(node);
    if (list) free(list->nodes);
    if (node->type == CIOPT_NODE_PROGRAM) _free_macros(node);
    _free_string_fields(node);
    free(node);
}

void ciopt_node_list_free(CioptNodeList *list)
{
    if (!list) return;
    free(list->nodes);
    list->nodes = NULL;
    list->count = 0;
    list->capacity = 0;
}

const char *ciopt_node_type_string(CioptNodeType type)
{
    if (type >= 0 && type < CIOPT_NODE_NULL)
        return _type_strings[type];
    return "unknown";
}

bool ciopt_node_is_loop(CioptNodeType type)
{
    return type == CIOPT_NODE_FOR ||
           type == CIOPT_NODE_WHILE ||
           type == CIOPT_NODE_DO_WHILE;
}

bool ciopt_node_is_jump(CioptNodeType type)
{
    return type == CIOPT_NODE_BREAK ||
           type == CIOPT_NODE_CONTINUE ||
           type == CIOPT_NODE_RETURN ||
           type == CIOPT_NODE_GOTO;
}
