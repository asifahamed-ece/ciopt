#include "terminal_reporter.h"
#include "../utils/string_builder.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

#ifdef _WIN32
/* Need Windows 10+ for ENABLE_VIRTUAL_TERMINAL_PROCESSING */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#endif

/* ANSI color codes */
#define ANSI_RESET   "\x1b[0m"
#define ANSI_RED     "\x1b[31m"
#define ANSI_GREEN   "\x1b[32m"
#define ANSI_YELLOW  "\x1b[33m"
#define ANSI_BLUE    "\x1b[34m"
#define ANSI_MAGENTA "\x1b[35m"
#define ANSI_CYAN    "\x1b[36m"
#define ANSI_BOLD    "\x1b[1m"
#define ANSI_DIM     "\x1b[2m"

/* Enable ANSI escape sequences on Windows 10+ */
static void _enable_ansi_on_windows(void)
{
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
}

static const char *_severity_color(Severity s)
{
    switch (s) {
        case SEVERITY_CRITICAL: return ANSI_RED ANSI_BOLD;
        case SEVERITY_WARNING:  return ANSI_YELLOW;
        case SEVERITY_INFO:     return ANSI_GREEN;
        default:                return ANSI_RESET;
    }
}

static const char *_severity_label(Severity s)
{
    switch (s) {
        case SEVERITY_CRITICAL: return "CRITICAL";
        case SEVERITY_WARNING:  return "WARNING";
        case SEVERITY_INFO:     return "INFO";
        default:                return "?";
    }
}

/* Print a format string, dropping ANSI colour codes when colour is off.
 * Control characters in arguments (file names, for example) are replaced, so
 * they cannot send escape sequences to the user's terminal. */
static void _emit(FILE *out, bool color, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    va_list copy;
    va_copy(copy, args);
    int len = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    char *text = len >= 0 ? (char *)malloc((size_t)len + 1) : NULL;
    if (text) {
        vsnprintf(text, (size_t)len + 1, fmt, args);
        for (char *p = text; *p; p++) {
            unsigned char ch = (unsigned char)*p;
            if (ch == 0x1b && p[1] == '[') {
                char *end = p + 2;
                while ((*end >= '0' && *end <= '9') || *end == ';') end++;
                if (*end == 'm') {
                    if (color) fwrite(p, 1, (size_t)(end - p) + 1, out);
                    p = end;
                    continue;
                }
            }
            fputc((ch < 0x20 && ch != '\n') || ch == 0x7f ? '?' : ch, out);
        }
        free(text);
    }
    va_end(args);
}

static Severity _worst_severity(const AnalysisReport *report)
{
    Severity worst = SEVERITY_INFO;
    for (size_t f = 0; f < report->files_count; f++)
        for (size_t i = 0; i < report->files[f]->functions_count; i++)
            if (report->files[f]->functions[i]->severity > worst)
                worst = report->files[f]->functions[i]->severity;
    return worst;
}

static bool _has_suggestions(const AnalysisReport *report)
{
    for (size_t f = 0; f < report->files_count; f++) {
        for (size_t i = 0; i < report->files[f]->functions_count; i++) {
            const FunctionReport *func = report->files[f]->functions[i];
            if ((func->patterns && func->patterns->count > 0) ||
                (func->complexity && !func->complexity_hidden &&
                 func->complexity->warnings_count > 0))
                return true;
        }
    }
    return false;
}

bool render_terminal(AnalysisReport *report, bool verbose, const char *output_path)
{
    if (!report) return false;

    /* Enable ANSI color support on Windows 10+ console */
    _enable_ansi_on_windows();

    FILE *out = stdout;
    if (output_path) {
        out = fopen(output_path, "w");
        if (!out) {
            fprintf(stderr, "Error: Cannot write to %s\n", output_path);
            return false;
        }
    }

    const char *no_color = getenv("NO_COLOR");
    bool color = !output_path && isatty(fileno(out)) && !(no_color && *no_color);

    /* Header Banner */
    _emit(out, color, ANSI_BOLD ANSI_CYAN "===============================================================" ANSI_RESET "\n");
    _emit(out, color, ANSI_BOLD "  CiOpt Analysis Report" ANSI_RESET " (v%s)\n", report->ciopt_version ? report->ciopt_version : CIOPT_VERSION);
    _emit(out, color, ANSI_BOLD ANSI_CYAN "===============================================================" ANSI_RESET "\n");
    _emit(out, color, "  Files analyzed     : %d\n", (int)report->files_count);
    _emit(out, color, "  Functions analyzed : %d\n", analysis_total_functions(report));
    _emit(out, color, "  Worst complexity   : %s%s" ANSI_RESET "\n",
            _severity_color(_worst_severity(report)),
            complexity_class_to_string(analysis_worst_complexity(report)));
    _emit(out, color, "  Total issues       : %d\n", analysis_total_issues(report));
    int hidden = analysis_hidden_findings(report);
    if (hidden > 0)
        _emit(out, color, "  Hidden by baseline : %d\n", hidden);
    _emit(out, color, "  Analysis time      : %.1f ms\n", report->analysis_duration_ms);
    _emit(out, color, ANSI_BOLD ANSI_CYAN "---------------------------------------------------------------" ANSI_RESET "\n\n");

    /* Per-file results */
    for (size_t f = 0; f < report->files_count; f++) {
        FileReport *fr = report->files[f];
        _emit(out, color, ANSI_BOLD ANSI_MAGENTA "[File]" ANSI_RESET " " ANSI_BOLD "%s" ANSI_RESET " (%d lines)\n",
                fr->filepath, fr->line_count);

        if (fr->parse_errors_count > 0) {
            for (size_t e = 0; e < fr->parse_errors_count; e++)
                _emit(out, color, "  " ANSI_RED "[ERROR] %s" ANSI_RESET "\n",
                        fr->parse_errors[e]);
        }

        for (size_t i = 0; i < fr->functions_count; i++) {
            FunctionReport *func = fr->functions[i];
            const char *tint = _severity_color(func->severity);
            const char *label = _severity_label(func->severity);

            _emit(out, color, "  %s[%-8s]%s " ANSI_BOLD "%s" ANSI_RESET " (L%d-%d) -> %s%s" ANSI_RESET "\n",
                    tint, label, ANSI_RESET,
                    func->name, func->lineno, func->end_lineno,
                    tint,
                    func->complexity ?
                        complexity_class_to_string(
                            func->complexity->estimated_complexity) : "Unknown");

            if (verbose && func->complexity) {
                /* Show explanations */
                for (size_t e = 0; e < func->complexity->explanations_count; e++) {
                    ComplexityExplanation *exp = &func->complexity->explanations[e];
                    _emit(out, color, "    " ANSI_DIM "- %s" ANSI_RESET " -> %s\n",
                            complexity_class_to_string(exp->complexity),
                            exp->description);
                }

                /* Show warnings */
                if (!func->complexity_hidden)
                for (size_t w = 0; w < func->complexity->warnings_count; w++) {
                    _emit(out, color, "    " ANSI_YELLOW "[!] Warning: %s" ANSI_RESET "\n",
                            func->complexity->warnings[w]);
                }
            }

            /* Show anti-patterns */
            if (func->patterns && func->patterns->count > 0) {
                for (size_t p = 0; p < func->patterns->count; p++) {
                    AntiPattern *ap = &func->patterns->anti_patterns[p];
                    _emit(out, color, "    " ANSI_RED "[!] Anti-Pattern: %s" ANSI_RESET " (L%d): %s\n",
                            ap->name, ap->lineno, ap->description);
                    if (ap->call_path)
                        _emit(out, color, "        Call path: %s\n", ap->call_path);
                    _emit(out, color, "        Suggestion: %s\n", ap->suggestion);
                }
            }

            /* Show dead code (Scoped to THIS function) */
            if (func->dead_code && func->dead_code->count > 0) {
                for (size_t d = 0; d < func->dead_code->count; d++) {
                    DeadCodeItem *dc = &func->dead_code->items[d];
                    _emit(out, color, "    " ANSI_DIM "[dead code] %s" ANSI_RESET " (L%d): %s\n",
                            dc->kind, dc->lineno, dc->description);
                }
            }
        }
        _emit(out, color, "\n");
    }

    /* Optimization Suggestions */
    if (_has_suggestions(report)) {
        _emit(out, color, ANSI_BOLD ANSI_YELLOW "Optimization Suggestions:" ANSI_RESET "\n");
        for (size_t f = 0; f < report->files_count; f++) {
            FileReport *fr = report->files[f];
            for (size_t i = 0; i < fr->functions_count; i++) {
                FunctionReport *func = fr->functions[i];
                if (func->patterns) {
                    for (size_t p = 0; p < func->patterns->count; p++) {
                        _emit(out, color, "  " ANSI_YELLOW "-" ANSI_RESET " %s:%s (L%d): %s\n",
                                fr->filepath, func->name,
                                func->patterns->anti_patterns[p].lineno,
                                func->patterns->anti_patterns[p].suggestion);
                    }
                }
                if (func->complexity && !func->complexity_hidden) {
                    for (size_t w = 0; w < func->complexity->warnings_count; w++) {
                        _emit(out, color, "  " ANSI_YELLOW "-" ANSI_RESET " %s:%s: %s\n",
                                fr->filepath, func->name,
                                func->complexity->warnings[w]);
                    }
                }
            }
        }
        _emit(out, color, "\n");
    }

    bool ok = fflush(out) == 0 && !ferror(out);
    if (output_path && fclose(out) != 0) ok = false;
    if (!ok) fprintf(stderr, "Error: Failed to write the report\n");
    return ok;
}
