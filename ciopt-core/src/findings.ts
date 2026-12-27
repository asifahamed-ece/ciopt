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
        severity: p.severity === 'critical' ? 'error' : p.severity === 'warning' ? 'warning' : 'information',
        code: p.name,
        message: lines(p.description, p.suggestion, p.call_path && `Call path: ${p.call_path}`),
        unreachable: false
    }));
    for (const d of f.dead_code) {
        findings.push({ lineno: d.lineno, severity: 'information', code: d.kind, message: lines(d.description, d.suggestion), unreachable: true });
    }
    // The report has no threshold, but a function that is critical without a
    // critical pattern can only be so because of its complexity.
    if (f.severity === 'critical' && !f.anti_patterns.some(p => p.severity === 'critical')) {
        findings.push({ lineno: f.lineno, severity: 'error', code: 'complexity', message: `${f.name} is ${f.complexity ?? 'Unknown'}`, unreachable: false });
    }
    for (const message of f.warnings ?? []) {
        findings.push({ lineno: f.lineno, severity: 'warning', code: 'complexity', message, unreachable: false });
    }
    return findings;
}

function lines(...parts: (string | undefined)[]): string {
    return parts.filter(Boolean).join('\n');
}

/** Start and end of the text in a line, without the spaces around it. */
export function textSpan(line: string): [start: number, end: number] {
    const end = line.trimEnd().length;
    return [Math.min(line.length - line.trimStart().length, end), end];
}
