#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "ciopt/api.h"
#include "ciopt/config.h"
#include "ciopt/reporting/terminal_reporter.h"
#include "ciopt/reporting/html_reporter.h"
#include "ciopt/reporting/json_reporter.h"
#include "ciopt/reporting/report.h"
#include "ciopt/utils/file_path.h"

/* Exit codes, as documented in the README. */
enum {
    EXIT_CLEAN = 0,
    EXIT_FAILED = 1,        /* bad usage, unreadable input, failed output */
    EXIT_EXCEEDED = 2       /* a function is critical or over the threshold */
};

#define DEFAULT_CONFIG_FILE ".ciopt.conf"

/* The report formats: name of the option, name in messages, and how to save it.
 * The terminal report reports its own errors. */
static const struct {
    const char *option;
    const char *title;
    ReportFormat format;
    const char *(*save)(AnalysisReport *report, const char *path);
    char *(*render)(AnalysisReport *report);
} FORMATS[] = {
    { "terminal", "Terminal", FORMAT_TERMINAL, NULL, NULL },
    { "html", "HTML", FORMAT_HTML, save_html_report, NULL },
    { "json", "JSON", FORMAT_JSON, save_json_report, render_json },
};

static void print_usage(FILE *out, const char *prog)
{
    fprintf(out, "CiOpt - C Code Complexity Analysis Engine v%s\n", CIOPT_VERSION);
    fprintf(out, "Developed by Asif Ahamed\n\n");
    fprintf(out, "Usage:\n");
    fprintf(out, "  %s analyze [options] <path>...\n", prog);
    fprintf(out, "  %s version\n", prog);
    fprintf(out, "  %s --help\n\n", prog);
    fprintf(out, "Options:\n");
    fprintf(out, "  --format, -f    terminal|html|json   Output format (default: terminal)\n");
    fprintf(out, "  --output, -o    FILE                 Output file path\n");
    fprintf(out, "  --verbose, -v                        Show detailed explanations\n");
    fprintf(out, "  --threshold     CLASS                Fail if any function is worse than this\n");
    fprintf(out, "                                       (default: O(n^2)). One of: O(1), O(log n),\n");
    fprintf(out, "                                       O(n), O(n log n), O(n^2), O(n^3), O(2^n)\n");
    fprintf(out, "  --config        FILE                 Read settings from this file (default:\n");
    fprintf(out, "                                       %s in the current directory, if any)\n\n",
            DEFAULT_CONFIG_FILE);
    fprintf(out, "Exit codes: 0 clean, 1 analysis failed, 2 critical finding or threshold exceeded\n");
}

static void print_version(void)
{
    printf("CiOpt v%s\n", CIOPT_VERSION);
    printf("C Code Complexity Analysis Engine\n");
    printf("Developed by Asif Ahamed\n");
    printf("Built: %s %s\n", __DATE__, __TIME__);
}

typedef struct {
    const char **paths;         /* points into argv */
    size_t paths_count;
    const char *output_path;
    const char *config_path;
    ReportFormat format;
    ComplexityClass threshold;
    bool has_threshold;
    bool verbose;
    bool help;
} Options;

static bool read_format(const char *value, ReportFormat *format)
{
    for (size_t i = 0; i < sizeof(FORMATS) / sizeof(FORMATS[0]); i++) {
        if (strcmp(value, FORMATS[i].option) != 0) continue;
        *format = FORMATS[i].format;
        return true;
    }
    fprintf(stderr, "Error: Unknown format '%s'\n", value);
    return false;
}

static bool is_option(const char *arg, const char *name, const char *short_name)
{
    return strcmp(arg, name) == 0 || (short_name && strcmp(arg, short_name) == 0);
}

/* Read an option that takes a value. Returns false after reporting an error. */
static bool read_value(Options *opts, const char *arg, const char *value)
{
    const char **text = is_option(arg, "--output", "-o") ? &opts->output_path :
                        is_option(arg, "--config", NULL) ? &opts->config_path : NULL;
    bool is_format = is_option(arg, "--format", "-f");
    if (!text && !is_format && !is_option(arg, "--threshold", NULL)) {
        fprintf(stderr, "Error: Unknown option '%s'\n", arg);
        return false;
    }
    if (!value) {
        fprintf(stderr, "Error: Option '%s' needs a value\n", arg);
        return false;
    }
    if (is_format) return read_format(value, &opts->format);
    if (text) {
        *text = value;
        return true;
    }
    opts->has_threshold = true;
    if (complexity_class_parse(value, &opts->threshold)) return true;
    fprintf(stderr, "Error: Unknown threshold '%s'\n", value);
    return false;
}

/* Parse the arguments after "analyze". Paths are moved to the front of argv.
 * Returns false after reporting an error. */
static bool parse_options(int argc, char *argv[], Options *opts)
{
    bool options_ended = false;
    opts->paths = (const char **)argv;
    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];
        if (options_ended || arg[0] != '-') {
            opts->paths[opts->paths_count++] = arg;
        } else if (strcmp(arg, "--") == 0) {
            options_ended = true;
        } else if (is_option(arg, "--verbose", "-v")) {
            opts->verbose = true;
        } else if (is_option(arg, "--help", "-h")) {
            opts->help = true;
            return true;
        } else {
            if (!read_value(opts, arg, i + 1 < argc ? argv[i + 1] : NULL)) return false;
            i++;
        }
    }
    if (opts->paths_count == 0) {
        fprintf(stderr, "Error: Missing path argument\n");
        return false;
    }
    return true;
}

/* Refuse to overwrite the very files being analyzed. */
static bool output_is_an_input(const AnalysisReport *report, const char *output_path)
{
    for (size_t f = 0; f < report->files_count; f++)
        if (path_same_file(report->files[f]->filepath, output_path)) return true;
    return false;
}

static bool write_report(AnalysisReport *report, const Options *opts)
{
    const char *output_path = opts->output_path;
    if (output_path && output_is_an_input(report, output_path)) {
        fprintf(stderr, "Error: Refusing to overwrite analyzed file %s\n", output_path);
        return false;
    }
    if (opts->format == FORMAT_TERMINAL)
        return render_terminal(report, opts->verbose, output_path);

    size_t i = 0;
    while (FORMATS[i].format != opts->format) i++;
    if (output_path) {
        if (!FORMATS[i].save(report, output_path)) {
            fprintf(stderr, "Error: Failed to write %s\n", output_path);
            return false;
        }
        printf("%s report saved to: %s\n", FORMATS[i].title, output_path);
        return true;
    }

    char *text = FORMATS[i].render(report);
    bool ok = text && puts(text) >= 0 && fflush(stdout) == 0;
    free(text);
    if (!ok) fprintf(stderr, "Error: Failed to write the report\n");
    return ok;
}

/* A file named with --config must exist; the default one may be missing. */
static bool load_config(AnalysisConfig *config, const char *path)
{
    if (!path) {
        path = DEFAULT_CONFIG_FILE;
        FILE *fp = fopen(path, "rb");
        if (!fp && errno == ENOENT) return true;
        if (fp) fclose(fp);
    }
    char error[1024];
    if (config_load_file(config, path, error, sizeof(error))) return true;
    fprintf(stderr, "Error: %s\n", error);
    return false;
}

/* Returns false after naming the paths that could not be parsed */
static bool all_parsed(const AnalysisReport *report)
{
    for (size_t i = 0; i < report->unparsed_paths_count; i++)
        fprintf(stderr, "Error: '%s' could not be parsed as C\n", report->unparsed_paths[i]);
    return report->unparsed_paths_count == 0;
}

static int analyze(const char *prog, int argc, char *argv[])
{
    Options opts = { .format = FORMAT_TERMINAL };
    if (!parse_options(argc, argv, &opts)) {
        fprintf(stderr, "Run '%s --help' for usage.\n", prog);
        return EXIT_FAILED;
    }
    if (opts.help) {
        print_usage(stdout, prog);
        return EXIT_CLEAN;
    }

    if (opts.format == FORMAT_HTML && !opts.output_path)
        opts.output_path = "ciopt_report.html";

    AnalysisConfig *config = config_create_default();
    if (!config) {
        fprintf(stderr, "Error: Failed to create configuration\n");
        return EXIT_FAILED;
    }
    config->verbose = opts.verbose;
    config->report_format = opts.format;
    if (!load_config(config, opts.config_path)) {
        config_free(config);
        return EXIT_FAILED;
    }
    if (opts.has_threshold) config_set_threshold(config, opts.threshold);

    int status = EXIT_FAILED;
    char error[4096];
    AnalysisReport *report = ciopt_analyze_paths(opts.paths, opts.paths_count, config,
                                                 error, sizeof(error));
    if (!report)
        fprintf(stderr, "Error: %s\n", error[0] ? error : "Out of memory");
    else if (write_report(report, &opts) && all_parsed(report))
        status = analysis_exceeds_threshold(report, config->complexity_warning_threshold)
            ? EXIT_EXCEEDED : EXIT_CLEAN;

    analysis_report_free(report);
    config_free(config);
    return status;
}

int main(int argc, char *argv[])
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif
    const char *prog = argc > 0 ? argv[0] : "ciopt";
    if (argc < 2) {
        print_usage(stderr, prog);
        return EXIT_FAILED;
    }
    if (strcmp(argv[1], "version") == 0 || strcmp(argv[1], "--version") == 0) {
        print_version();
        return EXIT_CLEAN;
    }
    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage(stdout, prog);
        return EXIT_CLEAN;
    }
    if (strcmp(argv[1], "analyze") == 0)
        return analyze(prog, argc - 2, argv + 2);

    fprintf(stderr, "Error: Unknown command '%s'\n", argv[1]);
    print_usage(stderr, prog);
    return EXIT_FAILED;
}
