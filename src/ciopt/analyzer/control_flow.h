#ifndef CIOPT_CONTROL_FLOW_H
#define CIOPT_CONTROL_FLOW_H

#include <stdbool.h>
#include "../parser/ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Test every node of a tree in evaluation order until pred returns true. */
typedef bool (*CioptPredicate)(CioptNode *node, void *ctx);
bool ciopt_any_node(CioptNode *root, CioptPredicate pred, void *ctx);

/* The condition or body of any loop node. */
CioptNode *ciopt_loop_condition(const CioptNode *loop);
CioptNode *ciopt_loop_body(const CioptNode *loop);

/* A loop with no condition and no break, return or goto out of it. */
bool ciopt_loop_is_endless(const CioptNode *loop);

/* True if control can never continue with the statement after this one. */
bool ciopt_never_continues(CioptNode *stmt);

/* True if running this loop body always leaves the loop. */
bool ciopt_always_leaves_loop(CioptNode *body);

/* True if a goto or switch can enter this statement from elsewhere. */
bool ciopt_has_entry_point(CioptNode *stmt);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_CONTROL_FLOW_H */
