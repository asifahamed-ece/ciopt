#ifndef CIOPT_TS_PARSER_H
#define CIOPT_TS_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include "ast.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Tree-sitter C parser bridge.
 *
 * Parses C source code using Tree-sitter and converts the CST into
 * our simplified CioptNode AST for analysis.
 *============================================================================*/

/* What could not be analyzed. The AST is still usable, but incomplete. */
typedef struct {
    int first_error_line;   /* 0 if the source parsed cleanly */
    int too_deep_line;      /* 0 unless code was nested beyond the limit */
    bool out_of_memory;     /* parts of the tree or of the macros are missing */
} TsParseInfo;

/* Parse C source code into our AST.
 * Returns the root CioptNode (CIOPT_NODE_PROGRAM) or NULL on failure.
 * Caller must free with ciopt_node_free(). */
CioptNode *ts_parse_c(const char *source, const char *filename);

/* As ts_parse_c, for a buffer of known length. info may be NULL. */
CioptNode *ts_parse_c_buffer(const char *source, size_t length, TsParseInfo *info);

/* Get the Tree-sitter C language definition.
 * Used to initialize the parser. */
const void *ts_c_language(void);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_TS_PARSER_H */
