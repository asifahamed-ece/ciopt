import { FunctionReport, Report } from './report';

/** One underline in the editor, without any VS Code types so it can be tested alone. */
export interface Finding {
    /** Counted from 1, as in the report. */
    lineno: number;
    severity: 'error' | 'warning' | 'information';
    /** The name of the rule. */
    code: string;
    message: string;
    unreachable: boolean;
}

export function findingsOf(report: Report): Finding[] {
    return report.files.flatMap(file => file.functions).flatMap(findingsOfFunction);
}

function findingsOfFunction(f: FunctionReport): Finding[] {
    const findings: Finding[] = f.anti_patterns.map(p => ({
        lineno: p.lineno,
        severity: severityOf(p.severity),
        code: p.name,
        message: lines(p.description, p.suggestion, p.call_path && `Call path: ${p.call_path}`),
        unreachable: false
    }));
    for (const d of f.dead_code) {
        findings.push({ lineno: d.lineno, severity: 'information', code: d.kind, message: lines(d.description, d.suggestion), unreachable: true });
    }
    // Older reports have no threshold, so a critical function without a
    // critical pattern can only be so because of its complexity.
    const criticalWithoutPattern = f.severity === 'critical' && !f.anti_patterns.some(p => p.severity === 'critical');
    if (f.exceeds_threshold === true || (f.exceeds_threshold === undefined && criticalWithoutPattern)) {
        findings.push({ lineno: f.lineno, severity: severityOf(f.severity), code: 'complexity', message: `${f.name} is ${f.complexity ?? 'Unknown'}`, unreachable: false });
    }
    for (const message of f.warnings ?? []) {
        findings.push({ lineno: f.lineno, severity: 'warning', code: 'complexity', message, unreachable: false });
    }
    return findings;
}

function severityOf(severity: string): Finding['severity'] {
    return severity === 'critical' ? 'error' : severity === 'warning' ? 'warning' : 'information';
}

function lines(...parts: (string | undefined)[]): string {
    return parts.filter(Boolean).join('\n');
}

/** Start and end of the text in a line, without the spaces around it. */
export function textSpan(line: string): [start: number, end: number] {
    const end = line.trimEnd().length;
    return [Math.min(line.length - line.trimStart().length, end), end];
}
