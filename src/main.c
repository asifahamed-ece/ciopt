#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#include "ciopt/api.h"
#include "ciopt/config.h"
#include "ciopt/reporting/terminal_reporter.h"
#include "ciopt/reporting/html_reporter.h"
#include "ciopt/reporting/json_reporter.h"
#include "ciopt/reporting/report.h"

/* Exit codes, as documented in the README. */
enum {
    EXIT_CLEAN = 0,
    EXIT_FAILED = 1,        /* bad usage, unreadable input, failed output */
    EXIT_EXCEEDED = 2       /* a function is critical or over the threshold */
};

#define DEFAULT_CONFIG_FILE ".ciopt.conf"

static void print_usage(FILE *out, const char *prog)
{
    fprintf(out, "CiOpt - C Code Complexity Analysis Engine v%s\n", CIOPT_VERSION);
    fprintf(out, "Developed by Asif Ahamed\n\n");
    fprintf(out, "Usage:\n");
    fprintf(out, "  %s analyze [options] <path>\n", prog);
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
    const char *path;
    const char *output_path;
    const char *config_path;
    ReportFormat format;
    ComplexityClass threshold;
    bool has_threshold;
    bool verbose;
    bool help;
} Options;

/* Parse the arguments after "analyze". Returns false after reporting an error. */
static bool parse_options(int argc, char *argv[], Options *opts)
{
    bool options_ended = false;
    for (int i = 0; i < argc; i++) {
        const char *arg = argv[i];
        if (options_ended || arg[0] != '-') {
            if (opts->path) {
                fprintf(stderr, "Error: Only one path is supported, got '%s' and '%s'\n",
                        opts->path, arg);
                return false;
            }
            opts->path = arg;
            continue;
        }
        if (strcmp(arg, "--") == 0) { options_ended = true; continue; }
        if (strcmp(arg, "--verbose") == 0 || strcmp(arg, "-v") == 0) { opts->verbose = true; continue; }
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) { opts->help = true; return true; }

        bool is_format = strcmp(arg, "--format") == 0 || strcmp(arg, "-f") == 0;
        bool is_output = strcmp(arg, "--output") == 0 || strcmp(arg, "-o") == 0;
        bool is_threshold = strcmp(arg, "--threshold") == 0;
        bool is_config = strcmp(arg, "--config") == 0;
        if (!is_format && !is_output && !is_threshold && !is_config) {
            fprintf(stderr, "Error: Unknown option '%s'\n", arg);
            return false;
        }
        if (i + 1 >= argc) {
            fprintf(stderr, "Error: Option '%s' needs a value\n", arg);
            return false;
        }
        const char *value = argv[++i];
        if (is_output) {
            opts->output_path = value;
        } else if (is_config) {
            opts->config_path = value;
        } else if (is_threshold) {
            if (!complexity_class_parse(value, &opts->threshold)) {
                fprintf(stderr, "Error: Unknown threshold '%s'\n", value);
                return false;
            }
            opts->has_threshold = true;
        } else if (strcmp(value, "terminal") == 0) {
            opts->format = FORMAT_TERMINAL;
        } else if (strcmp(value, "html") == 0) {
            opts->format = FORMAT_HTML;
        } else if (strcmp(value, "json") == 0) {
            opts->format = FORMAT_JSON;
        } else {
            fprintf(stderr, "Error: Unknown format '%s'\n", value);
            return false;
        }
    }
    if (!opts->path) {
        fprintf(stderr, "Error: Missing path argument\n");
        return false;
    }
    return true;
}

/* Refuse to overwrite the very files being analyzed. */
static bool output_is_an_input(const AnalysisReport *report, const char *output_path)
{
#ifdef _WIN32
    for (size_t f = 0; f < report->files_count; f++)
        if (_stricmp(report->files[f]->filepath, output_path) == 0) return true;
#else
    struct stat out_info, in_info;
    if (stat(output_path, &out_info) != 0) return false;
    if (!S_ISREG(out_info.st_mode)) return false;
    for (size_t f = 0; f < report->files_count; f++) {
        if (stat(report->files[f]->filepath, &in_info) == 0 &&
            in_info.st_dev == out_info.st_dev && in_info.st_ino == out_info.st_ino)
            return true;
    }
#endif
    return false;
}

static bool write_report(AnalysisReport *report, const Options *opts)
{
    const char *output_path = opts->output_path;
    if (opts->format == FORMAT_HTML && !output_path)
        output_path = "ciopt_report.html";

    if (output_path && output_is_an_input(report, output_path)) {
        fprintf(stderr, "Error: Refusing to overwrite analyzed file %s\n", output_path);
        return false;
    }

    if (opts->format == FORMAT_TERMINAL)
        return render_terminal(report, opts->verbose, output_path);

    if (output_path) {
        bool html = opts->format == FORMAT_HTML;
        const char *saved = html ? save_html_report(report, output_path)
                                 : save_json_report(report, output_path);
        if (!saved) {
            fprintf(stderr, "Error: Failed to write %s\n", output_path);
            return false;
        }
        printf("%s report saved to: %s\n", html ? "HTML" : "JSON", saved);
        return true;
    }

    char *json = render_json(report);
    bool ok = json && puts(json) >= 0 && fflush(stdout) == 0;
    free(json);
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
    errno = 0;
    AnalysisReport *report = ciopt_analyze(opts.path, config);
    if (!report) {
        fprintf(stderr, "Error: Cannot read '%s'%s%s\n", opts.path,
                errno ? ": " : "", errno ? strerror(errno) : "");
    } else if (report->files_count == 0) {
        fprintf(stderr, "Error: No .c or .h files found in '%s'\n", opts.path);
    } else if (write_report(report, &opts)) {
        size_t parse_errors = 0;
        for (size_t f = 0; f < report->files_count; f++)
            parse_errors += report->files[f]->parse_errors_count;
        if (parse_errors > 0 && analysis_total_functions(report) == 0) {
            fprintf(stderr, "Error: '%s' could not be parsed as C\n", opts.path);
        } else {
            status = analysis_exceeds_threshold(report, config->complexity_warning_threshold)
                ? EXIT_EXCEEDED : EXIT_CLEAN;
        }
    }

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
