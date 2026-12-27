#include "suppression.h"
#include <stdlib.h>

struct Suppressions {
    size_t count;
};

Suppressions *suppressions_read(const char *source, size_t length)
{
    (void)source;
    (void)length;
    return (Suppressions *)calloc(1, sizeof(Suppressions));
}

void suppressions_free(Suppressions *s)
{
    free(s);
}

void suppressions_apply(const Suppressions *s, const AnalysisConfig *config,
                        PatternAnalysis *patterns, DeadCodeAnalysis *dead_code)
{
    (void)s;
    (void)config;
    (void)patterns;
    (void)dead_code;
}
