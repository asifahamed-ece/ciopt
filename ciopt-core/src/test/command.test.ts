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
});
