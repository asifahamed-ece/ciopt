#include "embedded_rules.h"
#include "embedded_index.h"

int detect_embedded_issues(CioptNode *program, const AnalysisConfig *config,
                           PatternAnalysis **patterns, size_t count, FileCalls *calls)
{
    if (!program || !config || !patterns || !calls) return 0;
    FileIndex index;
    if (file_index_build(&index, program, config, patterns, count)) {
        summarize_interrupt_calls(&index, calls);
        if (index.count > 0) {      /* a header may have only macros */
            check_critical_sections(&index);
            check_task_returns(&index);
            check_missing_volatile(&index);
        }
    }
    bool failed = index.failed;
    file_index_free(&index);
    return failed ? -1 : 0;
}
