import * as path from 'path';

/** The parts of `ciopt analyze --format json` that the report uses. */
export interface AntiPattern { name: string; severity: string; lineno: number; description: string; suggestion: string; call_path?: string; }
export interface DeadCode { kind: string; lineno: number; description: string; suggestion?: string; }
export interface FunctionReport {
    name: string;
    lineno: number;
    end_lineno: number;
    severity: string;
    complexity?: string;
    /** The complexity is worse than the threshold. Missing in reports of older engines. */
    exceeds_threshold?: boolean;
    confidence?: number;
    explanations?: { lineno: number; description: string }[];
    warnings?: string[];
    anti_patterns: AntiPattern[];
    dead_code: DeadCode[];
}
export interface FileReport { path: string; line_count: number; parse_errors: string[]; functions: FunctionReport[]; }
export interface Report { files: FileReport[]; }

/** Best to worst, as printed by the engine. */
const CLASSES = ['O(1)', 'O(log n)', 'O(n)', 'O(n log n)', 'O(n^2)', 'O(n^3)', 'O(n^k)', 'O(2^n)', 'O(n!)'];
const SEVERITIES = ['critical', 'warning', 'info'];

/** Throws if the text is not a complete report about at least one file. */
export function parseReport(json: string): Report {
    const report = JSON.parse(json) as Report;
    if (!Array.isArray(report?.files) || report.files.length === 0) {
        throw new Error('The engine returned no results for this file.');
    }
    return report;
}

export function escapeHtml(value: unknown): string {
    const entities: Record<string, string> = { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' };
    return String(value ?? '').replace(/[&<>"']/g, c => entities[c]);
}

export function worstComplexity(functions: FunctionReport[]): string {
    const ranks = functions.map(f => CLASSES.indexOf(f.complexity ?? ''));
    const worst = Math.max(-1, ...ranks);
    return worst >= 0 ? CLASSES[worst] : functions.length > 0 ? 'Unknown' : 'N/A';
}

function severityOf(value: string): string {
    return SEVERITIES.includes(value) ? value : 'info';
}

function complexityClass(complexity: string): string {
    const level = CLASSES.indexOf(complexity);
    return level < 0 ? 'unknown' : level <= 1 ? 'good' : level <= 3 ? 'fair' : level <= 4 ? 'poor' : 'bad';
}

function renderFunction(f: FunctionReport): string {
    const severity = severityOf(f.severity);
    const complexity = f.complexity ?? 'Unknown';
    const findings = [
        ...f.anti_patterns.map(p => `<strong>Line ${escapeHtml(p.lineno)}:</strong> ${escapeHtml(p.description)}<br>${p.call_path ? `Call path: ${escapeHtml(p.call_path)}<br>` : ''}${escapeHtml(p.suggestion)}`),
        ...f.dead_code.map(d => `<strong>Line ${escapeHtml(d.lineno)}:</strong> ${escapeHtml(d.description)}`),
        ...(f.warnings ?? []).map(escapeHtml),
    ];
    const reasons = (f.explanations ?? []).map(e => `<li>${escapeHtml(e.description)}</li>`).join('');
    const confidence = f.confidence === undefined ? '' : `<span class="muted">${Math.round(f.confidence * 100)}% confidence</span>`;
    return `
        <div class="function ${severity}">
            <span class="badge ${severity}">${severity}</span>
            <strong>${escapeHtml(f.name)}</strong>
            <span class="muted">(L${escapeHtml(f.lineno)}-${escapeHtml(f.end_lineno)})</span>
            <span class="complexity ${complexityClass(complexity)}">${escapeHtml(complexity)}</span>
            ${confidence}
            ${findings.map(text => `<div class="finding">${text}</div>`).join('')}
            ${reasons ? `<details><summary>Why</summary><ul>${reasons}</ul></details>` : ''}
        </div>`;
}

function renderStat(label: string, value: string | number): string {
    return `<div class="stat"><div class="value">${escapeHtml(value)}</div><div class="muted">${label}</div></div>`;
}

export function renderReport(report: Report, filePath: string): string {
    const functions = report.files.flatMap(f => f.functions);
    functions.sort((a, b) => SEVERITIES.indexOf(severityOf(a.severity)) - SEVERITIES.indexOf(severityOf(b.severity)) || a.lineno - b.lineno);
    const parseErrors = report.files.flatMap(f => f.parse_errors);
    const issues = functions.reduce((n, f) => n + f.anti_patterns.length + f.dead_code.length + (f.warnings?.length ?? 0), 0);

    // The page has no scripts, and the policy below forbids any.
    return `<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>CiOpt-Core Report</title>
    <style>
        body { font-family: var(--vscode-font-family); color: var(--vscode-foreground); padding: 24px; line-height: 1.6; }
        h2 { margin: 0; }
        .muted { opacity: 0.75; font-size: 0.9em; }
        .stats { display: grid; grid-template-columns: repeat(auto-fit, minmax(140px, 1fr)); gap: 12px; margin: 20px 0; }
        .stat, .function, .notice { background: var(--vscode-textBlockQuote-background); border: 1px solid var(--vscode-panel-border); border-radius: 6px; padding: 12px 16px; }
        .stat { text-align: center; }
        .value { font-size: 1.6em; font-weight: bold; }
        .function { margin-bottom: 8px; border-left-width: 4px; }
        .function.critical { border-left-color: #f14c4c; }
        .function.warning, .notice { border-left: 4px solid #cca700; }
        .function.info { border-left-color: #3794ff; }
        .badge, .complexity { padding: 2px 8px; border-radius: 3px; font-size: 0.8em; font-weight: bold; }
        .badge { text-transform: uppercase; }
        .badge.critical, .complexity.bad { background: #c72e2e; color: #fff; }
        .badge.warning, .complexity.poor { background: #cca700; color: #000; }
        .badge.info, .complexity.fair { background: #0e639c; color: #fff; }
        .complexity.good { background: #89d185; color: #000; }
        .complexity.unknown { background: #6e6e6e; color: #fff; }
        .finding { margin-top: 8px; padding-left: 12px; border-left: 2px solid var(--vscode-panel-border); }
        details { margin-top: 8px; }
    </style>
</head>
<body>
    <h2>CiOpt-Core Report</h2>
    <div class="muted">${escapeHtml(path.basename(filePath))}</div>
    <div class="stats">
        ${renderStat('Functions', functions.length)}
        ${renderStat('Issues', issues)}
        ${renderStat('Worst complexity', worstComplexity(functions))}
    </div>
    ${parseErrors.map(e => `<div class="notice">${escapeHtml(e)}</div>`).join('')}
    ${functions.map(renderFunction).join('') || '<p>No functions found in this file.</p>'}
</body>
</html>`;
}
