import * as assert from 'assert';
import { FunctionReport, parseReport, renderReport, worstComplexity } from '../report';

function makeFunction(overrides: Partial<FunctionReport>): FunctionReport {
    return { name: 'f', lineno: 1, end_lineno: 2, severity: 'info', complexity: 'O(1)', anti_patterns: [], dead_code: [], ...overrides };
}

function render(functions: FunctionReport[], filePath = '/tmp/a.c', parseErrors: string[] = []): string {
    return renderReport({ files: [{ path: filePath, line_count: 2, parse_errors: parseErrors, functions }] }, filePath);
}

suite('Report', () => {
    test('lists functions of every severity', () => {
        const html = render(['info', 'warning', 'critical'].map(severity => makeFunction({ name: `fn_${severity}`, severity })));
        for (const severity of ['info', 'warning', 'critical']) {
            assert.ok(html.includes(`fn_${severity}`));
        }
        assert.ok(html.indexOf('fn_critical') < html.indexOf('fn_info'));
    });

    test('shows every finding with its suggestion', () => {
        const pattern = (lineno: number) => ({ name: 'p', severity: 'critical', lineno, description: `problem ${lineno}`, suggestion: `fix ${lineno}` });
        const html = render([makeFunction({ anti_patterns: [pattern(3), pattern(7)] })]);
        for (const text of ['problem 3', 'fix 3', 'problem 7', 'fix 7']) {
            assert.ok(html.includes(text));
        }
    });

    test('escapes text from the analyzed project', () => {
        const attack = '<img src=x onerror=alert(1)>';
        const html = render([makeFunction({ name: attack, warnings: [attack], complexity: attack })], `/tmp/${attack}.c`, [attack]);
        assert.ok(!html.includes('<img'));
        assert.ok(!html.includes('<script'));
        assert.ok(html.includes("default-src 'none'"));
    });

    test('shows parse errors and the real file name', () => {
        const html = render([], '/tmp/driver.h', ['Line 3: syntax not understood']);
        assert.ok(html.includes('driver.h'));
        assert.ok(html.includes('Line 3: syntax not understood'));
    });

    test('ranks complexity classes', () => {
        assert.strictEqual(worstComplexity([makeFunction({ complexity: 'O(n^2)' }), makeFunction({ complexity: 'O(n log n)' })]), 'O(n^2)');
        assert.strictEqual(worstComplexity([makeFunction({ complexity: 'Unknown' })]), 'Unknown');
        assert.strictEqual(worstComplexity([]), 'N/A');
    });

    test('rejects output that is not a complete report', () => {
        for (const text of ['', '{"files": [', '{"files": []}', 'null']) {
            assert.throws(() => parseReport(text));
        }
    });
});
