#ifndef CIOPT_SOURCE_CLEANER_H
#define CIOPT_SOURCE_CLEANER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What a blanked annotation said about the declaration it stood in */
enum {
    MARK_VOLATILE = 1,
    MARK_STATIC = 2,
    MARK_ISR = 4,
    MARK_NORETURN = 8,
    MARK_EXTERN = 16,
};

typedef struct {
    uint32_t position;      /* start of the first token after the annotation */
    unsigned kinds;
} SourceMark;

typedef struct {
    SourceMark *items;      /* in order of position */
    size_t count;
    size_t capacity;
    bool failed;            /* out of memory: marks are missing */
} SourceMarks;

/* Tree-sitter sees the source before the preprocessor, so a few very common
 * idioms look like syntax errors. This overwrites them in place, mostly with
 * spaces, and keeps every line and column where it was. source must have
 * length + 1 bytes. */
void source_clean(char *source, size_t length, SourceMarks *marks);

/* All marks from first to last, both included, combined. */
unsigned source_marks_between(const SourceMarks *marks, uint32_t first, uint32_t last);

void source_marks_free(SourceMarks *marks);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_SOURCE_CLEANER_H */
