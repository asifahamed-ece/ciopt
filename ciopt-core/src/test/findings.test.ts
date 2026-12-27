import * as assert from 'assert';
import { findingsOf, textSpan } from '../findings';
import { AntiPattern, FunctionReport } from '../report';

function findings(overrides: Partial<FunctionReport>) {
    const f: FunctionReport = { name: 'f', lineno: 4, end_lineno: 9, severity: 'info', complexity: 'O(1)', anti_patterns: [], dead_code: [], ...overrides };
    return findingsOf({ files: [{ path: 'a.c', line_count: 9, parse_errors: [], functions: [f] }] });
}

function pattern(overrides: Partial<AntiPattern>): AntiPattern {
    return { name: 'rule', severity: 'warning', lineno: 6, description: 'problem', suggestion: 'fix', ...overrides };
}

suite('Findings', () => {
    test('a function without findings has none', () => {
        assert.deepStrictEqual(findings({}), []);
        assert.deepStrictEqual(findings({ severity: 'warning', complexity: 'O(n^2)' }), []);
    });

    test('patterns keep their rule, line and severity', () => {
        const found = findings({ anti_patterns: ['critical', 'warning', 'info', 'new'].map(severity => pattern({ severity })) });
        assert.deepStrictEqual(found.map(f => f.severity), ['error', 'warning', 'information', 'information']);
        assert.deepStrictEqual(found[0], { lineno: 6, severity: 'error', code: 'rule', message: 'problem\nfix', unreachable: false });
    });

    test('the message has the call path', () => {
        const [found] = findings({ anti_patterns: [pattern({ call_path: 'USART1_IRQHandler -> log' })] });
        assert.strictEqual(found.message, 'problem\nfix\nCall path: USART1_IRQHandler -> log');
    });

    test('unreachable code is marked', () => {
        const [found] = findings({ dead_code: [{ kind: 'unreachable', lineno: 8, description: 'never runs', suggestion: 'remove it' }] });
        assert.deepStrictEqual(found, { lineno: 8, severity: 'information', code: 'unreachable', message: 'never runs\nremove it', unreachable: true });
    });

    test('complexity is shown at the first line of the function', () => {
        const found = findings({ severity: 'critical', complexity: 'O(2^n)', warnings: ['no end'] });
        assert.deepStrictEqual(found.map(f => [f.lineno, f.severity, f.code, f.message]), [
            [4, 'error', 'complexity', 'f is O(2^n)'],
            [4, 'warning', 'complexity', 'no end']
        ]);
    });

    test('a critical pattern does not count as complexity', () => {
        const found = findings({ severity: 'critical', complexity: 'O(n)', anti_patterns: [pattern({ severity: 'critical' })] });
        assert.deepStrictEqual(found.map(f => f.code), ['rule']);
    });

    test('complexity over the threshold is shown next to other findings', () => {
        const critical = pattern({ severity: 'critical' });
        const found = findings({ severity: 'critical', complexity: 'O(n^3)', exceeds_threshold: true, anti_patterns: [critical] });
        assert.deepStrictEqual(found.map(f => [f.code, f.lineno]), [['rule', 6], ['complexity', 4]]);
        const [warning] = findings({ severity: 'warning', complexity: 'O(n)', exceeds_threshold: true });
        assert.deepStrictEqual([warning.code, warning.severity], ['complexity', 'warning']);
        assert.deepStrictEqual(findings({ severity: 'warning', complexity: 'O(n^2)', exceeds_threshold: false }), []);
    });

    test('the span leaves out spaces around the text', () => {
        assert.deepStrictEqual(textSpan('\t  gets(s); '), [3, 11]);
        assert.deepStrictEqual(textSpan('gets(s);'), [0, 8]);
        assert.deepStrictEqual(textSpan('   '), [0, 0]);
        assert.deepStrictEqual(textSpan(''), [0, 0]);
    });
});
