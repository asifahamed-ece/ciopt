#include "json_reporter.h"
#include "../utils/string_builder.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Length of the valid UTF-8 sequence at p, or 0 if the bytes are not UTF-8. */
static size_t _utf8_length(const unsigned char *p)
{
    size_t len;
    unsigned min;
    unsigned cp;
    if (p[0] < 0x80) return 1;
    if ((p[0] & 0xE0) == 0xC0)      { len = 2; min = 0x80;    cp = p[0] & 0x1F; }
    else if ((p[0] & 0xF0) == 0xE0) { len = 3; min = 0x800;   cp = p[0] & 0x0F; }
    else if ((p[0] & 0xF8) == 0xF0) { len = 4; min = 0x10000; cp = p[0] & 0x07; }
    else return 0;
    for (size_t i = 1; i < len; i++) {
        if ((p[i] & 0xC0) != 0x80) return 0;   /* also stops at the NUL */
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return len;
}

static bool _append(StringBuilder *sb, const char *text)
{
    return sb_append(sb, text) == 0;
}

static bool _append_char(StringBuilder *sb, char ch)
{
    return sb_append_char(sb, ch) == 0;
}

/* Append str as a JSON string value. A NULL string becomes null. Returns false
 * on allocation failure. */
bool json_escape(StringBuilder *sb, const char *str)
{
    if (!str) return _append(sb, "null");

    bool ok = _append_char(sb, '"');
    const unsigned char *p = (const unsigned char *)str;
    while (ok && *p) {
        if (*p == '"' || *p == '\\') {
            ok = _append_char(sb, '\\') && _append_char(sb, (char)*p++);
        } else if (*p < 0x20 || *p == 0x7F) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", *p++);
            ok = _append(sb, buf);
        } else {
            size_t len = _utf8_length(p);
            if (len == 0) {
                ok = _append(sb, "\\ufffd");
                p++;
            } else {
                while (ok && len--) ok = _append_char(sb, (char)*p++);
            }
        }
    }
    return ok && _append_char(sb, '"');
}

/* Append `"key": escaped value` followed by `tail`. */
bool json_member(StringBuilder *sb, const char *key, const char *value,
                 const char *tail)
{
    return sb_appendf(sb, "\"%s\": ", key) == 0 &&
           json_escape(sb, value) &&
           _append(sb, tail);
}

static const char *_severity_name(Severity severity)
{
    switch (severity) {
        case SEVERITY_CRITICAL: return "critical";
        case SEVERITY_WARNING:  return "warning";
        default:                return "info";
    }
}

static void _render_function(StringBuilder *sb, const FunctionReport *func,
                             ComplexityClass threshold)
{
    const char *in = "          ";
    sb_append(sb, "        {\n");
    sb_append(sb, in); json_member(sb, "name", func->name, ",\n");
    sb_appendf(sb, "%s\"lineno\": %d,\n", in, func->lineno);
    sb_appendf(sb, "%s\"end_lineno\": %d,\n", in, func->end_lineno);
    sb_appendf(sb, "%s\"line_count\": %d,\n", in, func->line_count);

    if (func->complexity) {
        const ComplexityResult *c = func->complexity;
        sb_append(sb, in);
        json_member(sb, "complexity",
                     complexity_class_to_string(c->estimated_complexity), ",\n");
        sb_appendf(sb, "%s\"confidence\": %.2f,\n", in, c->confidence);

        sb_appendf(sb, "%s\"explanations\": [", in);
        for (size_t e = 0; e < c->explanations_count; e++) {
            const ComplexityExplanation *exp = &c->explanations[e];
            sb_append(sb, e ? ",\n            {" : "\n            {");
            json_member(sb, "source", exp->source, ", ");
            json_member(sb, "complexity", complexity_class_to_string(exp->complexity), ", ");
            sb_appendf(sb, "\"lineno\": %d, ", exp->lineno);
            json_member(sb, "description", exp->description, "}");
        }
        sb_append(sb, "],\n");

        sb_appendf(sb, "%s\"warnings\": [", in);
        if (!func->complexity_hidden) {
            for (size_t w = 0; w < c->warnings_count; w++) {
                if (w) sb_append(sb, ", ");
                json_escape(sb, c->warnings[w]);
            }
        }
        sb_append(sb, "],\n");
    }

    sb_appendf(sb, "%s\"anti_patterns\": [", in);
    for (size_t i = 0; func->patterns && i < func->patterns->count; i++) {
        const AntiPattern *ap = &func->patterns->anti_patterns[i];
        sb_append(sb, i ? ",\n            {" : "\n            {");
        json_member(sb, "name", ap->name, ", ");
        json_member(sb, "severity",
                     ap->severity == PATTERN_CRITICAL ? "critical" :
                     ap->severity == PATTERN_WARNING ? "warning" : "info", ", ");
        sb_appendf(sb, "\"lineno\": %d, \"end_lineno\": %d, ", ap->lineno, ap->end_lineno);
        if (ap->call_path) json_member(sb, "call_path", ap->call_path, ", ");
        json_member(sb, "description", ap->description, ", ");
        json_member(sb, "suggestion", ap->suggestion, "}");
    }
    sb_append(sb, "],\n");

    sb_appendf(sb, "%s\"dead_code\": [", in);
    for (size_t i = 0; func->dead_code && i < func->dead_code->count; i++) {
        const DeadCodeItem *dc = &func->dead_code->items[i];
        sb_append(sb, i ? ",\n            {" : "\n            {");
        json_member(sb, "kind", dc->kind, ", ");
        sb_appendf(sb, "\"lineno\": %d, \"end_lineno\": %d, ", dc->lineno, dc->end_lineno);
        json_member(sb, "description", dc->description, ", ");
        json_member(sb, "suggestion", dc->suggestion, "}");
    }
    sb_append(sb, "],\n");

    sb_appendf(sb, "%s\"exceeds_threshold\": %s,\n", in,
               function_exceeds_threshold(func, threshold) ? "true" : "false");
    sb_append(sb, in); json_member(sb, "severity", _severity_name(func->severity), "\n");
    sb_append(sb, "        }");
}

char *render_json(AnalysisReport *report)
{
    if (!report) return NULL;

    StringBuilder *sb = sb_create();
    if (!sb) return NULL;

    sb_append(sb, "{\n");
    sb_appendf(sb, "  \"tool\": \"CiOpt\",\n");
    sb_appendf(sb, "  \"version\": \"%s\",\n", report->ciopt_version);
    sb_appendf(sb, "  \"timestamp\": \"%s\",\n", report->timestamp);
    sb_appendf(sb, "  \"analysis_duration_ms\": %.1f,\n", report->analysis_duration_ms);
    sb_appendf(sb, "  \"total_files\": %zu,\n", report->files_count);
    sb_appendf(sb, "  \"total_functions\": %d,\n", analysis_total_functions(report));
    sb_appendf(sb, "  \"worst_complexity\": \"%s\",\n",
               complexity_class_to_string(analysis_worst_complexity(report)));
    sb_appendf(sb, "  \"total_issues\": %d,\n", analysis_total_issues(report));
    sb_appendf(sb, "  \"hidden_by_baseline\": %d,\n", analysis_hidden_findings(report));
    sb_append(sb, "  \"files\": [\n");

    for (size_t f = 0; f < report->files_count; f++) {
        const FileReport *fr = report->files[f];
        sb_append(sb, f ? ",\n    {\n      " : "    {\n      ");
        json_member(sb, "path", fr->filepath, ",\n");
        sb_appendf(sb, "      \"line_count\": %d,\n", fr->line_count);

        sb_append(sb, "      \"parse_errors\": [");
        for (size_t e = 0; e < fr->parse_errors_count; e++) {
            if (e) sb_append(sb, ", ");
            json_escape(sb, fr->parse_errors[e]);
        }
        sb_append(sb, "],\n      \"functions\": [\n");
        for (size_t i = 0; i < fr->functions_count; i++) {
            if (i) sb_append(sb, ",\n");
            _render_function(sb, fr->functions[i], report->complexity_threshold);
        }
        sb_append(sb, "\n      ]\n    }");
    }
    sb_append(sb, "\n");

    sb_append(sb, "  ]\n}\n");

    char *result = NULL;
    sb_free(sb, &result);
    return result;
}

const char *save_json_report(AnalysisReport *report, const char *output_path)
{
    if (!report || !output_path) return NULL;

    char *json = render_json(report);
    if (!json) return NULL;

    FILE *fp = fopen(output_path, "w");
    if (!fp) {
        free(json);
        return NULL;
    }

    bool ok = fputs(json, fp) >= 0;
    if (fclose(fp) != 0) ok = false;
    free(json);

    return ok ? output_path : NULL;
}
