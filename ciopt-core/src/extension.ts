import * as cp from 'child_process';
import * as fs from 'fs';
import * as path from 'path';
import * as vscode from 'vscode';
import { parseReport, renderReport } from './report';

const TIMEOUT_MS = 60_000;
const MAX_OUTPUT_BYTES = 64 * 1024 * 1024;

let panel: vscode.WebviewPanel | undefined;
let running: AbortController | undefined;

export function activate(context: vscode.ExtensionContext) {
    context.subscriptions.push(
        vscode.commands.registerCommand('ciopt-core.analyze', () => analyzeActiveFile(context)),
        { dispose: () => running?.abort() }
    );
}

async function analyzeActiveFile(context: vscode.ExtensionContext): Promise<void> {
    const document = vscode.window.activeTextEditor?.document;
    if (!document || !isCFile(document)) {
        vscode.window.showWarningMessage('CiOpt-Core: Open a C file first.');
        return;
    }
    // The engine reads the file from disk
    if (document.uri.scheme !== 'file') {
        vscode.window.showWarningMessage('CiOpt-Core: Save this file to your computer first.');
        return;
    }
    if (document.isDirty && !await document.save()) {
        vscode.window.showWarningMessage('CiOpt-Core: The file could not be saved, so it was not analyzed.');
        return;
    }

    const exeName = process.platform === 'win32' ? 'ciopt.exe' : 'ciopt';
    const enginePath = path.join(context.extensionPath, 'engine', exeName);
    if (!fs.existsSync(enginePath)) {
        vscode.window.showErrorMessage(`CiOpt-Core: This package has no engine for ${process.platform} (${process.arch}). Expected ${enginePath}.`);
        return;
    }

    running?.abort();       // only the latest request matters
    const run = new AbortController();
    running = run;
    const filePath = document.uri.fsPath;
    try {
        const output = await vscode.window.withProgress({
            location: vscode.ProgressLocation.Notification,
            title: 'CiOpt-Core: Analyzing code...',
            cancellable: true
        }, (_progress, token) => {
            token.onCancellationRequested(() => run.abort());
            return runEngine(enginePath, filePath, run.signal);
        });
        if (!run.signal.aborted) {
            showReport(renderReport(parseReport(output), filePath));
        }
    } catch (error) {
        if (!run.signal.aborted) {
            const reason = error instanceof Error ? error.message : String(error);
            vscode.window.showErrorMessage(`CiOpt-Core: Analysis failed. ${reason}`);
        }
    } finally {
        if (running === run) {
            running = undefined;
        }
    }
}

function isCFile(document: vscode.TextDocument): boolean {
    // VS Code treats .h files as C++ by default
    return document.languageId === 'c' || path.extname(document.fileName).toLowerCase() === '.h';
}

/** Resolves with the JSON report. Exit code 2 means "findings", not failure. */
export function runEngine(enginePath: string, filePath: string, signal?: AbortSignal): Promise<string> {
    return new Promise((resolve, reject) => {
        // The engine looks for .ciopt.conf in its current directory
        const cwd = vscode.workspace.getWorkspaceFolder(vscode.Uri.file(filePath))?.uri.fsPath ?? path.dirname(filePath);
        const options = { cwd, encoding: 'utf8' as const, timeout: TIMEOUT_MS, maxBuffer: MAX_OUTPUT_BYTES, windowsHide: true, signal };
        cp.execFile(enginePath, ['analyze', '--format', 'json', '--', filePath], options, (error, stdout, stderr) => {
            if (!error || error.code === 2) {
                resolve(stdout);
            } else if (error.killed && error.code !== 'ERR_CHILD_PROCESS_STDIO_MAXBUFFER') {
                reject(new Error(`The engine took longer than ${TIMEOUT_MS / 1000} seconds.`));
            } else {
                reject(new Error(stderr.trim() || error.message));
            }
        });
    });
}

function showReport(html: string): void {
    if (!panel) {
        panel = vscode.window.createWebviewPanel(
            'cioptCoreResults',
            'CiOpt-Core Report',
            { viewColumn: vscode.ViewColumn.Beside, preserveFocus: true },
            { enableScripts: false }
        );
        panel.onDidDispose(() => { panel = undefined; });
    }
    panel.webview.html = html;
    panel.reveal(undefined, true);
}

export function deactivate() {
    running?.abort();
}
