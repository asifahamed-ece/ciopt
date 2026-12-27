#include "embedded_rules.h"
#include "embedded_index.h"

int detect_embedded_issues(CioptNode *program, const AnalysisConfig *config,
                           PatternAnalysis **patterns, size_t count)
{
    if (!program || !config || !patterns || count == 0) return 0;
    FileIndex index;
    if (file_index_build(&index, program, config, patterns, count)) {
        check_interrupt_calls(&index, program);
        check_critical_sections(&index);
        check_task_returns(&index);
    }
    bool failed = index.failed;
    file_index_free(&index);
    return failed ? -1 : 0;
}
