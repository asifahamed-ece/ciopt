#!/usr/bin/env python3
"""Check ciopt against small C files that state the right answer.

usage: run_corpus.py path/to/ciopt [--all]

tests/corpus/*.c            // EXPECT <function> <class> | why
                            // PARSES (no syntax errors may be reported)
tests/corpus/detectors/*.c  // EXPECT_PATTERN <name|none>
                            // EXPECT_DEAD <number of unreachable statements>
tests/corpus/projects/*/    the same marks, with the path where there is one; one run for each folder
tests/corpus/embedded/*.c   // RULE <name>[: <call path>], on the line of the finding
                            Any finding without such a mark fails.
                            // SUGGESTS <text> after it must be in the suggestion
KNOWN lists answers that are wrong but accepted, with the current result. A
change in either direction fails, so the list cannot go stale.
"""
import glob, json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
KNOWN = {
    "goto_loop:f": "Unknown",       # loops built from goto are not analyzed
    "macro_loop:f": "O(1)",         # a loop hidden in a macro; reported as a parse error
    # Detectors that do not exist
    "d_unused_var": "- dead=0",
    "malloc_in_loop": "- dead=0",
    "malloc_no_null": "- dead=0",
    "sprintf_unsafe": "- dead=0",
    "strcpy_unsafe": "- dead=0",
}


def analyze(exe, path):
    run = subprocess.run([exe, "analyze", path, "--format", "json"],
                         capture_output=True, text=True, timeout=20)
    if run.returncode not in (0, 2):
        return None, f"exit {run.returncode}: {run.stderr.strip()[:200]}"
    report = json.loads(run.stdout)["files"][0]
    if "// PARSES" in open(path, encoding="utf-8").read() and report["parse_errors"]:
        return None, report["parse_errors"][0]
    return report["functions"], None


def main():
    exe, show_all = sys.argv[1], "--all" in sys.argv
    total = failed = known = 0

    def check(name, want, got):
        nonlocal total, failed, known
        total += 1
        ok = got == want
        if not ok and KNOWN.get(name) == got:
            known += 1
            ok = True
        elif ok and name in KNOWN:
            ok, got = False, f"{got} (now right: remove it from KNOWN)"
        failed += not ok
        if show_all or not ok:
            print(f"{'ok  ' if ok else 'FAIL'} {name:34} want {want:24} got {got}")

    for path in sorted(glob.glob(HERE + "/corpus/*.c")):
        source, stem = open(path, encoding="utf-8").read(), os.path.basename(path)[:-2]
        functions, error = analyze(exe, path)
        found = {f["name"]: f["complexity"] for f in functions or []}
        for name, want in re.findall(r"^// EXPECT (\S+) (.+?) \|", source, re.M):
            check(f"{stem}:{name}", want, error or found.get(name, "missing"))

    for path in sorted(glob.glob(HERE + "/corpus/detectors/*.c")):
        source, stem = open(path, encoding="utf-8").read(), os.path.basename(path)[:-2]
        functions, error = analyze(exe, path)
        patterns = sorted({p["name"] for f in functions or [] for p in f["anti_patterns"]})
        dead = sum(len(f["dead_code"]) for f in functions or [])
        want = sorted(x for x in re.findall(r"^// EXPECT_PATTERN (\S+)", source, re.M) if x != "none")
        want_dead = int(re.search(r"^// EXPECT_DEAD (\d+)", source, re.M)[1])
        check(stem, f"{','.join(want) or '-'} dead={want_dead}",
              error or f"{','.join(patterns) or '-'} dead={dead}")

    for path in sorted(glob.glob(HERE + "/corpus/embedded/*.c")):
        lines, stem = open(path, encoding="utf-8").read().splitlines(), os.path.basename(path)[:-2]
        suggests = [(n, m) for n, line in enumerate(lines, 1)
                    for m in re.findall(r"// SUGGESTS (.+?)\s*$", line)]
        lines = [line.split("// SUGGESTS")[0] for line in lines]
        functions, error = analyze(exe, path)
        marks = [(n, *m) for n, line in enumerate(lines, 1)
                 for m in re.findall(r"// RULE (\w+)(?:: (.+?))?\s*$", line)]
        paths_wanted = {(n, rule) for n, rule, call_path in marks if call_path}
        want = sorted(f"{n}:{rule}:{call_path}" for n, rule, call_path in marks)
        got = sorted(f"{p['lineno']}:{p['name']}:"
                     + (p.get("call_path", "") if (p["lineno"], p["name"]) in paths_wanted else "")
                     for f in functions or [] for p in f["anti_patterns"])
        check(stem, "; ".join(want) or "-", error or "; ".join(got) or "-")
        advice = [(p["lineno"], p["suggestion"]) for f in functions or [] for p in f["anti_patterns"]]
        missing = [f"{n}: {text}" for n, text in suggests
                   if not any(line == n and text in said for line, said in advice)]
        if suggests:
            check(stem + ":suggestions", "-", "; ".join(missing) or "-")

    # Each folder is analyzed in one run, in both orders of its files
    for folder in sorted(glob.glob(HERE + "/corpus/projects/*/")):
        files = sorted(glob.glob(folder + "*.[ch]"))
        marks = [f"{os.path.basename(path)}:{n}:{rule}:{call_path}" for path in files
                 for n, line in enumerate(open(path, encoding="utf-8"), 1)
                 for rule, call_path in re.findall(r"// RULE (\w+)(?:: (.+?))?\s*$", line)]
        for order, paths in (("", files), (":reversed", files[::-1])):
            run = subprocess.run([exe, "analyze", *paths, "--format", "json"],
                                 capture_output=True, text=True, timeout=20)
            got = [f"{os.path.basename(f['path'])}:{p['lineno']}:{p['name']}:{p.get('call_path', '')}"
                   for f in json.loads(run.stdout or '{"files": []}')["files"]
                   for fn in f["functions"] for p in fn["anti_patterns"]]
            check(os.path.basename(folder[:-1]) + order, "; ".join(sorted(marks)), "; ".join(sorted(got)))

    print(f"=== Corpus: {total - failed - known} right, {known} known limits, {failed} failed ===")
    return failed > 0


sys.exit(main())
