#!/usr/bin/env python3
"""Check exit codes, output formats and file handling of the ciopt program.

usage: run_cli.py path/to/ciopt
"""
import json, os, subprocess, sys, tempfile

EXE = os.path.abspath(sys.argv[1])
LINEAR = "int f(int*a,int n){int s=0;for(int i=0;i<n;i++)s+=a[i];return s;}\n"
QUADRATIC = "int g(int*a,int n){int s=0;for(int i=0;i<n;i++)for(int j=0;j<n;j++)s+=a[j];return s;}\n"
failed = total = 0


def run(*args, **kwargs):
    return subprocess.run([EXE, "analyze", *args], capture_output=True, timeout=60, **kwargs)


def check(name, ok, detail=""):
    global failed, total
    total += 1
    failed += not ok
    if not ok:
        print(f"FAIL {name} {detail}")


def exits(want, *args):
    got = run(*args)
    check(f"exit {want}: {' '.join(args)[-70:]}", got.returncode == want, f"got {got.returncode} {got.stderr[:200]}")
    return got


with tempfile.TemporaryDirectory() as tmp:
    def write(name, text):
        path = os.path.join(tmp, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(text.encode())
        return path

    linear, quadratic = write("linear.c", LINEAR), write("quadratic.c", QUADRATIC)
    exits(0, linear)
    exits(0, "--verbose", linear)
    exits(0, "--help")
    exits(0, "--", linear)
    exits(0, quadratic)                                 # default limit is O(n^2)
    for limit in ("O(n)", "O(n log n)"):
        exits(2, quadratic, "--threshold", limit)
    for limit in ("O(n^2)", "O(n\u00b2)", "O(n\u00b3)", "O(2^n)"):
        exits(0, quadratic, "--threshold", limit)
    exits(1)
    exits(1, os.path.join(tmp, "missing.c"))
    exits(1, linear, quadratic)
    exits(1, linear, "--bogus")
    exits(1, linear, "--format")
    exits(1, linear, "--format", "xml")
    exits(1, linear, "--threshold", "fast")
    exits(1, linear, "-o", os.path.join(tmp, "no", "dir"))
    exits(1, linear, "-o", linear)
    check("input is left alone", open(linear).read() == LINEAR)
    os.mkdir(os.path.join(tmp, "empty"))
    exits(1, os.path.join(tmp, "empty"))
    if os.path.exists("/dev/full"):
        for fmt in ("terminal", "json", "html"):
            exits(1, linear, "-f", fmt, "-o", "/dev/full")

    write("tree/b.c", LINEAR)
    write("tree/a/deep/a.h", "#ifndef H\n#define H\n" + QUADRATIC + "#endif\n")
    write("tree/.git/x.c", LINEAR)
    if os.name == "posix":
        os.symlink("..", os.path.join(tmp, "tree", "a", "loop"))
    report = json.loads(run(os.path.join(tmp, "tree"), "-f", "json").stdout)
    names = [os.path.relpath(f["path"], os.path.join(tmp, "tree")) for f in report["files"]]
    check("directory scan", names == [os.path.join("a", "deep", "a.h"), "b.c"], names)

    bad = json.loads(run(write("bad.c", "int f(int n) { return n +; }\n"), "-f", "json").stdout)
    check("syntax errors are reported", len(bad["files"][0]["parse_errors"]) == 1)

    named = run(write("caf\u00e9 \u0ba4\u0bae\u0bbf\u0bb4\u0bcd/n\u00e4me.c", LINEAR), "-f", "json")
    check("non-English path", named.returncode == 0 and
          json.loads(named.stdout.decode("utf-8"))["files"][0]["path"].endswith("n\u00e4me.c"), named.stderr[:200])

    if os.name == "posix":
        page = os.path.join(tmp, "page.html")
        run(write("html/<img src=x>.c", LINEAR), "-f", "html", "-o", page)
        check("HTML is escaped", "<img" not in open(page).read())
        raw = os.path.join(tmp.encode(), b"bad\xff.c")
        try:
            with open(raw, "w") as f:
                f.write(LINEAR)
        except OSError:
            pass                                        # file system insists on UTF-8
        else:
            got = subprocess.run([EXE.encode(), b"analyze", raw, b"-f", b"json"], capture_output=True)
            json.loads(got.stdout.decode("utf-8"))
        check("no colour codes in a pipe", b"\x1b" not in run(linear).stdout)

    # Code that used to crash the analyzer
    loops = "for(int i=0;i<n;i++)"
    for name, text in {
        "loops": f"void f(int n){{{loops * 65};}}",
        "loops_deep": f"void f(int n){{{loops * 20000};}}",
        "parens": "int f(int n){return " + "(" * 30000 + "n" + ")" * 30000 + ";}",
        "sum": "int f(int n){return n" + "+1" * 30000 + ";}",
        "else_if": "int f(int n){" + "if(n)n++;else " * 20000 + "n--;return n;}",
        "pointer": "void f(int *p){*p=1;}",
        "empty": "",
        "nul": "int f(void){return 1;}\0int g(void){return 2;}",
    }.items():
        got = run(write(name + ".c", text), "-f", "json")
        check(f"survives {name}", got.returncode in (0, 1, 2) and b"Sanitizer" not in got.stderr,
              f"exit {got.returncode} {got.stderr[:300]}")

print(f"=== CLI: {total - failed} passed, {failed} failed ===")
sys.exit(failed > 0)
