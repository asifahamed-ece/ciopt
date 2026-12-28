#ifndef CIOPT_CONFIG_H
#define CIOPT_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Configuration types and enums for CiOpt analysis.
 *============================================================================*/

#define CIOPT_VERSION "0.4.0"

/* Severity levels for analysis findings */
typedef enum {
    SEVERITY_INFO = 0,
    SEVERITY_WARNING,
    SEVERITY_CRITICAL
} Severity;

/* Output formats */
typedef enum {
    FORMAT_TERMINAL = 0,
    FORMAT_HTML,
    FORMAT_JSON,
    FORMAT_SARIF
} ReportFormat;

/* Known algorithmic complexity classes, ordered from best to worst */
typedef enum {
    COMPLEXITY_O_1 = 0,         /* O(1) */
    COMPLEXITY_O_LOG_N,         /* O(log n) */
    COMPLEXITY_O_N,             /* O(n) */
    COMPLEXITY_O_N_LOG_N,       /* O(n log n) */
    COMPLEXITY_O_N_SQUARED,     /* O(n²) */
    COMPLEXITY_O_N_CUBED,       /* O(n³) */
    COMPLEXITY_O_N_K,           /* O(nᵏ) polynomial, k > 3 */
    COMPLEXITY_O_2_N,           /* O(2ⁿ) */
    COMPLEXITY_O_N_FACTORIAL,   /* O(n!) */
    COMPLEXITY_UNKNOWN          /* Unknown */
} ComplexityClass;

/* Get string representation of a complexity class */
const char *complexity_class_to_string(ComplexityClass c);

/* Get rank for comparison (higher = worse) */
int complexity_class_rank(ComplexityClass c);

/* Compare two complexity classes */
int complexity_class_compare(ComplexityClass a, ComplexityClass b);

/* Parse "O(n^2)" style text. Returns false if the text is not a known class. */
bool complexity_class_parse(const char *text, ComplexityClass *out);

/* Analysis configuration */
typedef struct {
    ComplexityClass complexity_warning_threshold;   /* Flag as warning at this level */
    ComplexityClass complexity_critical_threshold;  /* Flag as critical at this level */
    int max_nesting_depth;                          /* Max nesting before warning */
    bool detect_dead_code;                          /* Enable dead code detection */
    bool detect_anti_patterns;                      /* Enable anti-pattern detection */
    bool detect_data_structure_issues;              /* Enable data structure analysis */
    bool detect_recursion_issues;                   /* Enable recursion analysis */
    bool detect_embedded_issues;                    /* Enable interrupt and RTOS checks */
    ReportFormat report_format;                     /* Output format */
    char *output_path;                              /* Output file path (optional) */
    bool include_source;                            /* Include source snippets in reports */
    bool verbose;                                   /* Verbose output */
    size_t file_extensions_count;                   /* Number of file extensions */
    char **file_extensions;                         /* File extensions to analyze */
    size_t exclude_dirs_count;                      /* Number of excluded dirs */
    char **exclude_dirs;                            /* Directory names to exclude */
    size_t isr_handlers_count;
    char **isr_handlers;                            /* More interrupt handler names */
    size_t isr_unsafe_calls_count;
    char **isr_unsafe_calls;                        /* More calls forbidden in interrupts */
    size_t disabled_rules_count;
    char **disabled_rules;                          /* Rules that report nothing */
    struct Baseline *baseline;                      /* Known findings to hide, or NULL; not
                                                       owned. See reporting/baseline.h */
    char *fingerprint_base;                         /* Directory for reported fingerprints,
                                                       or NULL; owned */
} AnalysisConfig;

/* Create default analysis configuration. Caller must free with config_free(). */
AnalysisConfig *config_create_default(void);

/* Free analysis configuration */
void config_free(AnalysisConfig *config);

/* Set the level that counts as a warning. A looser threshold also relaxes the
 * level called critical. */
void config_set_threshold(AnalysisConfig *config, ComplexityClass threshold);

/* Is this rule in disabled_rules? '-' and '_' are the same. */
bool config_rule_disabled(const AnalysisConfig *config, const char *rule);

/* Add the settings of a configuration file. On failure, returns false and
 * writes a message such as "path:3: unknown key 'x'" to error; settings before
 * that line stay in effect. */
bool config_load_file(AnalysisConfig *config, const char *path,
                      char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_CONFIG_H */