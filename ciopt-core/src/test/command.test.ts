import * as assert from 'assert';
import * as fs from 'fs';
import * as os from 'os';
import * as path from 'path';
import * as vscode from 'vscode';
import { runEngine } from '../extension';
import { parseReport } from '../report';

/** Runs the real command with the real engine, as a user would. */
suite('Analyze command', () => {
    const extension = vscode.extensions.getExtension('asifahamed-ece.ciopt-core');
    const engine = path.join(extension?.extensionPath ?? '', 'engine', process.platform === 'win32' ? 'ciopt.exe' : 'ciopt');
    const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'ciopt caf\u00e9 '));
    const file = path.join(folder, 'n\u00e4me.c');

    suiteSetup(function () {
        if (!fs.existsSync(engine)) {
            assert.ok(!process.env.REQUIRE_ENGINE, `No engine at ${engine}`);
            this.skip();
        }
        fs.writeFileSync(file, 'void f(char *d, char **w, int n) { for (int i = 0; i < n; i++) strcat(d, w[i]); }\n');
    });

    suiteTeardown(() => fs.rmSync(folder, { recursive: true, force: true }));

    test('engine reports findings', async () => {
        const report = parseReport(await runEngine(engine, file));
        assert.strictEqual(report.files[0].functions[0].complexity, 'O(n^2)');
        assert.strictEqual(report.files[0].functions[0].anti_patterns[0].name, 'strcat_in_loop');
    });

    test('settings are read from the folder of the file', async () => {
        const settings = path.join(folder, '.ciopt.conf');
        fs.writeFileSync(settings, 'disable = strcat_in_loop\n');
        try {
            const report = parseReport(await runEngine(engine, file));
            assert.strictEqual(report.files[0].functions[0].anti_patterns.length, 0);
        } finally {
            fs.rmSync(settings);
        }
    });

    test('engine failures are errors', async () => {
        await assert.rejects(runEngine(engine, path.join(folder, 'missing.c')), /Cannot read/);
    });

    test('command opens one report beside the code', async function () {
        this.timeout(30_000);
        const reports = () => vscode.window.tabGroups.all.flatMap(group => group.tabs).filter(tab => tab.label === 'CiOpt-Core Report');
        await vscode.window.showTextDocument(await vscode.workspace.openTextDocument(file));
        for (let run = 0; run < 2; run++) {
            await vscode.commands.executeCommand('ciopt-core.analyze');
            for (let wait = 0; wait < 50 && reports().length === 0; wait++) {
                await new Promise(resolve => setTimeout(resolve, 100));
            }
            assert.strictEqual(reports().length, 1);
        }
    });

    suite('underlines', () => {
        const uri = vscode.Uri.file(file);
        const source = 'void f(char *d, char **w, int n) {\n    for (int i = 0; i < n; i++)\n        strcat(d, w[i]);  \n    return;\n    n = 1;\n}\n';
        const underlines = () => vscode.languages.getDiagnostics(uri).filter(d => d.source === 'CiOpt');
        const setAnalyzeOnSave = (value: boolean | undefined) =>
            vscode.workspace.getConfiguration('ciopt-core').update('analyzeOnSave', value, vscode.ConfigurationTarget.Global);

        async function until(condition: () => boolean, what: string): Promise<void> {
            for (let wait = 0; wait < 100 && !condition(); wait++) {
                await new Promise(resolve => setTimeout(resolve, 100));
            }
            assert.ok(condition(), what);
        }

        async function replaceText(document: vscode.TextDocument, text: string): Promise<void> {
            const edit = new vscode.WorkspaceEdit();
            edit.replace(uri, new vscode.Range(0, 0, document.lineCount, 0), text);
            assert.ok(await vscode.workspace.applyEdit(edit));
            assert.ok(await document.save());
        }

        suiteTeardown(() => setAnalyzeOnSave(undefined));

        test('the command underlines the findings', async function () {
            this.timeout(30_000);
            const document = await vscode.workspace.openTextDocument(file);
            await vscode.window.showTextDocument(document);
            await replaceText(document, source);
            await vscode.commands.executeCommand('ciopt-core.analyze');
            const [pattern, dead] = underlines().sort((a, b) => a.range.start.line - b.range.start.line);
            assert.strictEqual(pattern.code, 'strcat_in_loop');
            assert.strictEqual(pattern.severity, vscode.DiagnosticSeverity.Error);
            assert.ok(pattern.range.isEqual(new vscode.Range(2, 8, 2, 24)));
            assert.strictEqual(dead.code, 'unreachable');
            assert.strictEqual(dead.severity, vscode.DiagnosticSeverity.Information);
            assert.deepStrictEqual(dead.tags, [vscode.DiagnosticTag.Unnecessary]);
            assert.ok(dead.range.isEqual(new vscode.Range(4, 4, 4, 10)));
        });

        test('saving analyzes only when the setting is on', async function () {
            this.timeout(60_000);
            const document = await vscode.workspace.openTextDocument(file);
            await vscode.window.showTextDocument(document);
            const before = underlines().length;
            await replaceText(document, 'int g;\n');
            await new Promise(resolve => setTimeout(resolve, 1000));
            assert.strictEqual(underlines().length, before);

            await setAnalyzeOnSave(true);
            await replaceText(document, source);
            await replaceText(document, 'void f(void) { }\n');
            await until(() => underlines().length === 0, 'old findings are removed');
            await replaceText(document, source);
            await until(() => underlines().length === 2, 'new findings are shown');
        });

        test('a failed analysis removes old findings', async function () {
            this.timeout(30_000);
            const settings = path.join(folder, '.ciopt.conf');
            const document = await vscode.workspace.openTextDocument(file);
            fs.writeFileSync(settings, 'nonsense\n');
            try {
                await replaceText(document, source + '\n');
                await until(() => underlines().length === 0, 'old findings are removed');
            } finally {
                fs.rmSync(settings);
            }
        });

        test('closing the file removes its findings', async function () {
            this.timeout(60_000);
            const document = await vscode.workspace.openTextDocument(file);
            await vscode.window.showTextDocument(document);
            await replaceText(document, source);
            await until(() => underlines().length === 2, 'findings are shown');
            // Changing the language closes the document and opens it again at once.
            // VS Code may keep the document of a closed tab for some minutes.
            await setAnalyzeOnSave(false);
            await vscode.languages.setTextDocumentLanguage(document, 'plaintext');
            await until(() => underlines().length === 0, 'findings are removed');
        });
    });
});
