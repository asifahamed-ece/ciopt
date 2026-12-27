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

    # Several paths
    def listed(*args, **kwargs):
        got = run(*args, "-f", "json", **kwargs)
        return [f["path"] for f in json.loads(got.stdout)["files"]] if got.stdout else got.stderr

    tree, deep = os.path.join(tmp, "tree"), os.path.join("tree", "a", "deep", "a.h")
    check("two files, in the given order", listed(quadratic, linear) == [quadratic, linear])
    check("options between paths", exits(2, linear, "--threshold", "O(n)", quadratic).stdout.count(b"[File]") == 2)
    check("paths after --", run(linear, "--", quadratic).stdout.count(b"[File]") == 2)
    check("same file twice", listed("linear.c", os.path.join(".", "linear.c"), linear, cwd=tmp) == ["linear.c"])
    check("a file and its directory", listed(deep, "tree", cwd=tmp) == [deep, os.path.join("tree", "b.c")])
    check("a directory and its file", listed("tree", deep, "tree", cwd=tmp) == [deep, os.path.join("tree", "b.c")])
    links = os.path.join(tmp, "links")
    os.mkdir(links)
    os.link(linear, os.path.join(links, "hard.c"))
    if os.name == "posix":
        os.symlink(linear, os.path.join(links, "soft.c"))
        os.symlink(tree, os.path.join(tmp, "tree_link"))
        check("linked directory", len(listed(tree, os.path.join(tmp, "tree_link"))) == 2)
    check("links", listed(links, linear) == [os.path.join(links, "hard.c")])
    for bad_path in (os.path.join(tmp, "missing.c"), os.path.join(tmp, "empty"), os.path.join(tmp, "bad only.c")):
        if bad_path.endswith("only.c"):
            write("bad only.c", "= = (\n")
        for order in ((bad_path, quadratic), (quadratic, bad_path)):
            got = exits(1, *order, "--threshold", "O(n)")
            check("bad path is named", os.path.basename(bad_path).encode() in got.stderr, got.stderr)
    write("mostly bad/a.c", "= = (\n")
    write("mostly bad/b.c", LINEAR)
    exits(0, os.path.join(tmp, "mostly bad"))
    exits(1, os.path.join(tmp, "mostly bad"), os.path.join(tmp, "mostly bad", "a.c"))
    if os.name == "posix" and os.geteuid() != 0:            # root can read everything
        os.chmod(write("secret.c", LINEAR), 0)
        got = exits(1, linear, os.path.join(tmp, "secret.c"))
        check("forbidden file", b"secret.c': Permission denied" in got.stderr, got.stderr)
        os.remove(os.path.join(tmp, "secret.c"))
    exits(1, quadratic, linear, "-o", linear)
    os.chdir(tmp)
    exits(1, linear, "-o", os.path.join(".", "tree", "..", "linear.c"))
    os.chdir(os.path.dirname(EXE))
    check("inputs are left alone", open(linear).read() == LINEAR)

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

    # Silencing findings. Each case lists the lines that must still be reported.
    def reported(text, *args, **kwargs):
        got = run(write("silence.c", text), "-f", "json", *args, **kwargs)
        if got.returncode == 1:
            return got.stderr
        return [item["lineno"] for f in json.loads(got.stdout.decode("utf-8"))["files"]
                for func in f["functions"] for item in func["anti_patterns"] + func["dead_code"]]

    def silences(name, text, want):
        got = reported(text)
        check(f"silence: {name}", got == want, f"got {got}, want {want}")

    F = "char *gets(char *);\nvoid f(char *b)\n{\n"           # the body starts on line 4
    silences("no marker", F + "gets(b);\n}\n", [4])
    silences("same line", F + "gets(b); // ciopt-ignore: unsafe_gets\n}\n", [])
    silences("only that line", F + "gets(b); // ciopt-ignore: unsafe_gets\ngets(b);\n}\n", [5])
    silences("block comment", F + "gets(b); /* ciopt-ignore: unsafe_gets */\n}\n", [])
    silences("comment before the code", F + "/* ciopt-ignore: unsafe_gets */ gets(b);\ngets(b);\n}\n", [5])
    silences("line above", F + "// ciopt-ignore: unsafe_gets\ngets(b);\ngets(b);\n}\n", [6])
    silences("comments between", F + "// ciopt-ignore: unsafe_gets\n  /* a\n\n b */\n// c\ngets(b);\n}\n", [])
    silences("blank line between", F + "// ciopt-ignore: unsafe_gets\n\ngets(b);\n}\n", [6])
    silences("line of spaces between", F + "// ciopt-ignore: unsafe_gets\n// c\n \t\n// d\ngets(b);\n}\n", [8])
    silences("nothing below", F + "gets(b); }\n// ciopt-ignore: unsafe_gets\n", [4])
    silences("nothing below, no newline", F + "gets(b); }\n/* ciopt-ignore: unsafe_gets */", [4])
    silences("block ends just above",
             F + "/* ciopt-ignore: unsafe_gets\n * needed\n */\ngets(b);\ngets(b);\n}\n", [8])
    silences("marker inside a longer comment", F + "/*\n * ciopt-ignore: unsafe_gets\n */\ngets(b);\n}\n", [])
    silences("block that starts after code",
             F + "gets(b); /* note\nciopt-ignore: unsafe_gets */\ngets(b);\n}\n", [4])
    silences("block with code after its end",
             F + "/* ciopt-ignore: unsafe_gets\n*/ gets(b);\ngets(b);\n}\n", [6])
    silences("doc comment", F + "/// ciopt-ignore: unsafe_gets\ngets(b);\n/** ciopt-ignore: unsafe_gets */\ngets(b);\n}\n", [])
    silences("dash and reason", F + "gets(b); // ciopt-ignore: unsafe-gets -- old, trusted input\n}\n", [])
    silences("reason without a space", F + "gets(b); // ciopt-ignore:unsafe_gets--old\n}\n", [])
    silences("other rule", F + "gets(b); // ciopt-ignore: realloc_in_loop\n}\n", [4])
    silences("longer name", F + "gets(b); // ciopt-ignore: unsafe_gets2\n}\n", [4])
    silences("no rule", F + "gets(b); // ciopt-ignore\ngets(b); // ciopt-ignore:\n}\n", [4, 5])
    silences("rule only in the reason", F + "gets(b); // ciopt-ignore: -- unsafe_gets\n}\n", [4])
    silences("marker not first", F + "// gets(b); // ciopt-ignore: unsafe_gets\ngets(b);\n}\n", [5])
    silences("text after an empty comment", F + "/**/ ciopt-ignore: unsafe_gets;\ngets(b);\n}\n", [5])
    silences("string", F + 'gets(b); puts("// ciopt-ignore: unsafe_gets");\n}\n', [4])
    silences("string with quotes", F + 'gets(b); puts("\\"// ciopt-ignore: unsafe_gets");\n}\n', [4])
    silences("quote characters", F + "gets(b); g('\"', '\\''); // ciopt-ignore: unsafe_gets\n}\n", [])
    silences("comment sign in a string", F + 'puts("/*"); // x\ngets(b); // ciopt-ignore: unsafe_gets\n}\n', [])
    silences("character literal", F + "gets(b); g('// ciopt-ignore: unsafe_gets');\n}\n", [4])
    silences("digit separators", F + "g(1'000); gets(b); // ciopt-ignore: unsafe_gets\n"
             "g(0xF'F + 1'000'000 + 1.5'0); gets(b); // ciopt-ignore: unsafe_gets\n}\n", [])
    for prefix in ("L", "u", "U", "u8"):
        silences(f"{prefix} literal", F + f"g({prefix}'\"', {prefix}'a'); gets(b); // ciopt-ignore: unsafe_gets\n"
                 f"gets(b); g({prefix}'// ciopt-ignore: unsafe_gets');\n}}\n", [5])
    silences("continued name", F + "gets(b); g\\\n// ciopt-ignore: unsafe_gets\ngets(b);\n}\n", [4])
    silences("continued string", F + 'puts("a\\\n// ciopt-ignore: unsafe_gets"); gets(b);\n}\n', [5])
    silences("continued comment", F + "// ciopt-ignore: \\\nunsafe_gets \\\nmore\ngets(b);\n}\n", [])
    silences("code swallowed by a comment", F + "// ciopt-ignore: unsafe_gets \\\ngets(b);\ngets(b);\ngets(b);\n}\n", [7])
    silences("continued line", F + "gets \\\n(b); // ciopt-ignore: unsafe_gets\n}\n", [4])
    silences("CRLF", (F + "// ciopt-ignore: unsafe_gets\ngets(b);\n\n// ciopt-ignore: \\\nunsafe_gets\n"
                      "gets(b);\ngets(b);\n}\n").replace("\n", "\r\n"), [10])
    silences("no final newline", F + "gets(b); } // ciopt-ignore: unsafe_gets", [])
    silences("byte order mark", "\ufeff// ciopt-ignore: unsafe_gets\nvoid f(char *b) { gets(b); }\n", [])
    for tail in ("/", "\\", '"', "'", "/*", "/* *", "//", "// ciopt-ignore:", "// ciopt-ignore: a,", '"\\'):
        got = run(write("open.c", F + "gets(b); }\n" + tail), "-f", "json")
        check(f"survives a file ending in {tail}", got.returncode == 2 and b"Sanitizer" not in got.stderr,
              f"exit {got.returncode} {got.stderr[:300]}")

    G = "void *realloc(void *, int);\nvoid f(char *b, int n)\n{\nfor (int i = 0; i < n; i++) {\n"
    both = "b = realloc(gets(b), i);"
    silences("both rules", G + both + "\n}}\n", [5, 5])
    silences("two rules", G + both + " // ciopt-ignore: unsafe_gets , realloc-in-loop: why\n}}\n", [])
    silences("two comments", G + "// ciopt-ignore: unsafe_gets\n" + both + " /* ciopt-ignore: realloc_in_loop */\n}}\n", [])
    silences("one of two rules", G + both + " // ciopt-ignore: unsafe_gets\n}}\n", [5])

    D = "int f(int n)\n{\nreturn n;\n"
    silences("unreachable code", D + "n++; // ciopt-ignore: unreachable\nn--;\n}\n", [5])
    silences("unreachable code below", D + "// ciopt-ignore: unreachable\nn++;\n}\n", [])

    exits(2, write("gets.c", F + "gets(b);\n}\n"))
    exits(0, write("quiet.c", F + "gets(b); // ciopt-ignore: unsafe_gets\n}\n"))
    left = json.loads(run(write("left.c", G + both + " // ciopt-ignore: unsafe_gets\n}}\n"), "-f", "json").stdout)
    check("severity counts what is left", left["files"][0]["functions"][0]["severity"] == "warning")
    none = json.loads(run(write("none.c", G + "b = realloc(b, i); // ciopt-ignore: realloc_in_loop\n}}\n"), "-f", "json").stdout)
    check("silenced warning leaves no severity", none["files"][0]["functions"][0]["severity"] == "info")
    many = 20000
    text = F + "// ciopt-ignore: unsafe_gets\ngets(b);\ngets(b);\n" * many + "}\n"
    check("many markers", len(reported(text)) == many)

    # Configuration file
    gets, dead = os.path.join(tmp, "gets.c"), write("dead.c", D + "n++;\n}\n")
    cube = write("cube.c", "int h(int n){int s=0;" + "".join(
        f"for(int {v}=0;{v}<n;{v}++)" for v in "ijk") + "s++;return s;}\n")
    conf = os.path.join(tmp, "my.conf")

    def config(text):
        with open(conf, "wb") as f:
            f.write(text if isinstance(text, bytes) else text.encode())

    def accepts(name, text, want, *args):
        config(text)
        got = run("--config", conf, *args)
        check(f"config: {name}", got.returncode == want, f"got {got.returncode} {got.stderr[:200]}")

    def rejects(text, line, message):
        config(text)
        got = run(linear, "--config", conf)
        want = f"{conf}:{line}: {message}"
        check(f"config error: {text!r}", got.returncode == 1 and want in got.stderr.decode("utf-8"),
              f"got {got.returncode} {got.stderr[:200]}, want {want}")

    accepts("empty file", "", 2, gets)
    accepts("disable", "disable = unsafe_gets", 0, gets)
    accepts("dash", "disable=unsafe-gets\n", 0, gets)
    accepts("comments, spaces and CRLF", "\ufeff# note\r\n\r\n \t disable\t =  realloc_in_loop ,unsafe_gets \r\n", 0, gets)
    accepts("repeated key", "disable = unsafe_gets\ndisable = realloc_in_loop\n", 0, gets)
    accepts("handler names", "isr_handlers = my_uart_isr, board_tick\nisr_unsafe_calls = my_log\n", 2, gets)
    for rule in ("strcat_in_loop", "strlen_in_loop_condition", "isr_unsafe_call", "isr_mutex",
                 "isr_slow_call", "blocking_in_critical", "task_returns", "unreachable"):
        accepts(rule, f"disable = {rule}\n", 0, linear)
    TICK = "void board_tick(void)\n{\nmy_log(1);\nxQueueSend(q, 0, 0);\n}\n"
    HANDLER = "void EXTI0_IRQHandler(void)\n{\nmy_log(1);\nxQueueSend(q, 0, 0);"
    config("isr_handlers = other, board_tick\n")
    check("isr_handlers", reported(TICK) == [] and reported(TICK, "--config", conf) == [4])
    config("isr_unsafe_calls = my_log\n")
    check("isr_unsafe_calls", reported(HANDLER + "\n}\n") == [4] and
          reported(HANDLER + "\n}\n", "--config", conf) == [3, 4] and
          reported(TICK, "--config", conf) == [])
    check("isr_unsafe_calls names a macro",
          reported("#define my_log(x) ((x)++)\n" + HANDLER + "\n}\n", "--config", conf) == [4, 5])
    silences("interrupt finding", HANDLER + " // ciopt-ignore: isr-unsafe-call\n}\n", [])
    silences("other interrupt rule", HANDLER + " // ciopt-ignore: isr-slow-call\n}\n", [4])

    config("disable = unreachable\n")
    check("disable unreachable code", reported(D + "n++;\n}\n") == [4] and
          reported(D + "n++;\n}\n", "--config", conf) == [])

    accepts("strict threshold", "threshold = O(n)\n", 2, quadratic)
    accepts("last threshold", "threshold = O(n)\nthreshold = O(n^2)\n", 0, quadratic)
    accepts("option wins", "threshold = O(n)\n", 0, quadratic, "--threshold", "O(n^2)")
    accepts("option before the file", "threshold = O(2^n)\n", 2, "--threshold", "O(n)", quadratic)
    accepts("default threshold", "", 2, cube)
    accepts("loose threshold", "threshold = O(n\u00b3)\n", 0, cube)
    accepts("stricter option restores the critical level", "threshold = O(2^n)\n", 2, cube, "--threshold", "O(n^2)")

    write("dirs/Drivers/a.c", LINEAR)
    write("dirs/build/b.c", LINEAR)
    write("dirs/src/c.c", LINEAR)
    config("exclude_dirs = Drivers\nexclude_dirs = Middle wares\n")
    report = json.loads(run(os.path.join(tmp, "dirs"), "-f", "json", "--config", conf).stdout)
    check("exclude_dirs adds to the defaults",
          [os.path.basename(f["path"]) for f in report["files"]] == ["c.c"], report["files"])

    rejects("# x\n\ncolour = red\n", 3, "unknown key 'colour'")
    rejects("disable = unsafe_get\n", 1, "unknown rule 'unsafe_get'")
    rejects("disable = unsafe_gets # loud\n", 1, "unknown rule 'unsafe_gets # loud'")
    rejects("\r\nthreshold = fast\r\n", 2, "unknown threshold 'fast'")
    rejects("threshold =\n", 1, "'threshold' needs a value")
    for text in ("disable =", "disable = ,", "disable = unsafe_gets,", "exclude_dirs = a,,b", "isr_handlers = "):
        rejects(text, 1, f"empty name in '{text.split()[0]}'")
    rejects("disable\n", 1, "expected 'key = value'")
    rejects("= x\n", 1, "expected 'key = value'")
    rejects("isr_handlers = my isr\n", 1, "'my isr' is not a function name")
    rejects("isr_unsafe_calls = log()\n", 1, "'log()' is not a function name")
    rejects("exclude_dirs = Drivers/CMSIS\n", 1, "'Drivers/CMSIS' is a path; use a folder name")
    rejects(b"disable = unsafe_gets\n\0\n", 2, "not a text file")
    rejects("isr_handlers = " + "x" * 5000 + "!\n", 1, "'xxx")

    exits(1, linear, "--config")
    missing = exits(1, linear, "--config", os.path.join(tmp, "missing.conf"))
    check("missing --config is named", b"missing.conf" in missing.stderr, missing.stderr)
    exits(1, linear, "--config", os.path.join(tmp, "empty"))
    check("usage names --config", b"--config" in run("--help").stdout)

    check("no .ciopt.conf", run(gets, cwd=tmp).returncode == 2)
    write(".ciopt.conf", "disable = unsafe_gets\n")
    check(".ciopt.conf is used", run("gets.c", cwd=tmp).returncode == 0)
    config("")
    check("--config replaces .ciopt.conf", run(gets, "--config", conf, cwd=tmp).returncode == 2)
    write(".ciopt.conf", "\nbogus = 1\n")
    got = run(linear, cwd=tmp)
    check("error in .ciopt.conf", got.returncode == 1 and b".ciopt.conf:2: unknown key 'bogus'" in got.stderr, got.stderr)
    if os.name == "posix" and os.geteuid() != 0:            # root can read everything
        os.chmod(os.path.join(tmp, ".ciopt.conf"), 0)
        got = run(linear, cwd=tmp)
        check("forbidden .ciopt.conf", got.returncode == 1 and b"cannot read '.ciopt.conf'" in got.stderr, got.stderr)
    os.remove(os.path.join(tmp, ".ciopt.conf"))
    os.mkdir(os.path.join(tmp, ".ciopt.conf"))
    got = run(linear, cwd=tmp)
    check("unreadable .ciopt.conf", got.returncode == 1 and b".ciopt.conf" in got.stderr, got.stderr)

print(f"=== CLI: {total - failed} passed, {failed} failed ===")
sys.exit(failed > 0)
