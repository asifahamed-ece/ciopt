import * as cp from 'child_process';
import * as fs from 'fs';
import * as path from 'path';
import * as vscode from 'vscode';
import { Finding, findingsOf, textSpan } from './findings';
import { parseReport, renderReport, Report } from './report';

const TIMEOUT_MS = 60_000;
const MAX_OUTPUT_BYTES = 64 * 1024 * 1024;

interface Run { controller: AbortController; quiet: boolean; savedAgain: boolean; }

let panel: vscode.WebviewPanel | undefined;
let panelFile: string | undefined;
let findings: vscode.DiagnosticCollection;
let log: vscode.LogOutputChannel;
/** At most one run for each file. The key is the URI. */
const runs = new Map<string, Run>();

export function activate(context: vscode.ExtensionContext) {
    findings = vscode.languages.createDiagnosticCollection('ciopt');
    log = vscode.window.createOutputChannel('CiOpt-Core', { log: true });
    context.subscriptions.push(
        findings,
        log,
        vscode.commands.registerCommand('ciopt-core.analyze', () => analyzeActiveFile(context)),
        vscode.workspace.onDidSaveTextDocument(document => {
            if (shouldAnalyzeOnSave(document)) {
                void analyzeQuietly(context, document);
            } else {
                findings.delete(document.uri);
            }
        }),
        vscode.workspace.onDidCloseTextDocument(document => findings.delete(document.uri)),
        { dispose: abortAll }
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

    try {
        const report = await vscode.window.withProgress({
            location: vscode.ProgressLocation.Notification,
            title: 'CiOpt-Core: Analyzing code...',
            cancellable: true
        }, (_progress, token) => analyze(context, document, false, token));
        if (report) {
            showReport(report, document.uri.fsPath);
        }
    } catch (error) {
        vscode.window.showErrorMessage(`CiOpt-Core: Analysis failed. ${reasonOf(error)}`);
    }
}

/** Updates the underlines, and the report if it already shows this file. */
async function analyzeQuietly(context: vscode.ExtensionContext, document: vscode.TextDocument): Promise<void> {
    const current = runs.get(document.uri.toString());
    if (current && !current.quiet) {
        current.savedAgain = true;      // the user waits for that run, so do not stop it
        return;
    }
    const filePath = document.uri.fsPath;
    try {
        const report = await analyze(context, document, true);
        if (report && panel && panelFile === filePath) {
            panel.webview.html = renderReport(report, filePath);
        }
    } catch (error) {
        log.error(`${filePath}: ${reasonOf(error)}`);
    }
}

/** Runs the engine and shows its findings. Resolves with nothing if the run was stopped. */
async function analyze(context: vscode.ExtensionContext, document: vscode.TextDocument, quiet: boolean, token?: vscode.CancellationToken): Promise<Report | undefined> {
    const key = document.uri.toString();
    const version = document.version;
    for (const [otherKey, other] of runs) {
        // Only the latest request for a file matters, and there is only one report panel
        if (otherKey === key || (!quiet && !other.quiet)) {
            other.controller.abort();
        }
    }
    const run: Run = { controller: new AbortController(), quiet, savedAgain: false };
    const { signal } = run.controller;
    runs.set(key, run);
    token?.onCancellationRequested(() => run.controller.abort());
    try {
        const report = parseReport(await runEngine(findEngine(context), document.uri.fsPath, signal));
        if (signal.aborted) {
            return undefined;
        }
        if (!document.isClosed) {
            if (document.version !== version) {
                findings.delete(document.uri);
            } else if (shouldShowFindings(document, report)) {
                findings.set(document.uri, findingsOf(report).map(finding => toDiagnostic(finding, document)));
            } else {
                findings.delete(document.uri);
            }
        }
        return report;
    } catch (error) {
        if (signal.aborted) {
            return undefined;
        }
        findings.delete(document.uri);      // they belong to an older version of the file
        throw error;
    } finally {
        if (runs.get(key) === run) {
            runs.delete(key);
            if (run.savedAgain) {
                void analyzeQuietly(context, document);
            }
        }
    }
}

function findEngine(context: vscode.ExtensionContext): string {
    const enginePath = path.join(context.extensionPath, 'engine', process.platform === 'win32' ? 'ciopt.exe' : 'ciopt');
    if (!fs.existsSync(enginePath)) {
        throw new Error(`This package has no engine for ${process.platform} (${process.arch}). Expected ${enginePath}.`);
    }
    return enginePath;
}

function toDiagnostic(finding: Finding, document: vscode.TextDocument): vscode.Diagnostic {
    const severities = {
        error: vscode.DiagnosticSeverity.Error,
        warning: vscode.DiagnosticSeverity.Warning,
        information: vscode.DiagnosticSeverity.Information
    };
    // The file may have become shorter since it was read
    const line = Math.min(Math.max(finding.lineno - 1, 0), document.lineCount - 1);
    const [start, end] = textSpan(document.lineAt(line).text);
    const diagnostic = new vscode.Diagnostic(new vscode.Range(line, start, line, end), finding.message, severities[finding.severity]);
    diagnostic.source = 'CiOpt';
    diagnostic.code = finding.code;
    if (finding.unreachable) {
        diagnostic.tags = [vscode.DiagnosticTag.Unnecessary];
    }
    return diagnostic;
}

function shouldAnalyzeOnSave(document: vscode.TextDocument): boolean {
    return document.uri.scheme === 'file' && isCFile(document)
        && vscode.workspace.getConfiguration('ciopt-core', document).get('analyzeOnSave', false);
}

function reasonOf(error: unknown): string {
    return error instanceof Error ? error.message : String(error);
}

function abortAll(): void {
    for (const run of runs.values()) {
        run.savedAgain = false;
        run.controller.abort();
    }
}

function isCFile(document: vscode.TextDocument): boolean {
    // VS Code treats .h files as C++ by default
    return document.languageId === 'c' || path.extname(document.fileName).toLowerCase() === '.h';
}

function shouldShowFindings(document: vscode.TextDocument, report: Report): boolean {
    // A C++ header often cannot be parsed as C, and its parser errors are not findings
    return !(path.extname(document.fileName).toLowerCase() === '.h'
        && document.languageId !== 'c'
        && report.files.some(file => file.parse_errors.length > 0));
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

function showReport(report: Report, filePath: string): void {
    if (!panel) {
        panel = vscode.window.createWebviewPanel(
            'cioptCoreResults',
            'CiOpt-Core Report',
            { viewColumn: vscode.ViewColumn.Beside, preserveFocus: true },
            { enableScripts: false }
        );
        panel.onDidDispose(() => { panel = undefined; });
    }
    panelFile = filePath;
    panel.webview.html = renderReport(report, filePath);
    panel.reveal(undefined, true);
}

export function deactivate() {
    abortAll();
}
