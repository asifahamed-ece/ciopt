#!/usr/bin/env python3
"""Check exit codes, output formats and file handling of the ciopt program.

usage: run_cli.py path/to/ciopt
"""
import json, os, re, subprocess, sys, tempfile, urllib.parse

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
        for fmt in ("terminal", "json", "html", "sarif"):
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

    # Baseline
    known = os.path.join(tmp, "known.txt")
    PROJECT = ("char *gets(char *);\nvoid *realloc(void *, int);\nint f(char *b, int n)\n{\n"
               "gets(b);\nfor (int i = 0; i < n; i++)\n  b = realloc(b, i);\nreturn n;\nn++;\n}\n"
               + QUADRATIC + "void EXTI0_IRQHandler(void)\n{\n  xQueueSend(q, 0, 0);\n}\n")
    project = write("project/src/a b%.c", PROJECT)

    def save(*args, **kwargs):
        got = run(*args, "--write-baseline", known, "--threshold", "O(n)", **kwargs)
        check("baseline is written", got.returncode == 0 and b"known.txt" in got.stderr, got.stderr)
        return open(known, "rb").read()

    def left(text=None, *args, **kwargs):
        """The exit code, the names still reported, and the number hidden"""
        if text is not None:
            write("project/src/a b%.c", text)
        got = run(*(args or [project]), "--baseline", known, "--threshold", "O(n)", "-f", "json", **kwargs)
        if got.returncode == 1:
            return got.stderr
        report = json.loads(got.stdout)
        found = [item.get("name", item.get("kind")) for f in report["files"] for func in f["functions"]
                 for item in func["anti_patterns"] + func["dead_code"]]
        return got.returncode, found, report["hidden_by_baseline"]

    def hides(name, text, want, *args, **kwargs):
        got = left(text, *args, **kwargs)
        check(f"baseline: {name}", got == want, f"got {got}, want {want}")

    saved = save(project)
    check("baseline is readable", saved.startswith(b"# ciopt baseline 1\n") and saved.count(b"\n") == 7 and
          b" 1 project/src/a b%.c: f: unsafe_gets\n" in saved and
          b": EXTI0_IRQHandler: isr_unsafe_call (EXTI0_IRQHandler -> xQueueSend)\n" in saved and
          b": g: complexity (O(n^2))\n" in saved, saved)
    entries = [line.split(b" ", 2)[2] for line in saved.splitlines()[2:]]
    check("baseline is sorted", entries == sorted(entries), entries)

    def fnv(*texts):
        value = 0xcbf29ce484222325
        for byte in b"".join(text.encode() + b"\0" for text in texts):
            value = (value ^ byte) * 0x100000001b3 % 2**64
        return value

    # "gets(b);" without the end-of-text byte: the number must be the same on every system
    line = fnv("gets(b);") * pow(0x100000001b3, -1, 2**64) % 2**64
    number = b"%016x" % fnv("unsafe_gets", "project/src/a b%.c", "f", "", "%016x" % line)
    check("fingerprint never changes", number == b"ad02895e414ff7f0" and number + b" 1 project/src/a b%.c: f: unsafe_gets" in saved, saved)
    hides("nothing new", None, (0, [], 5))
    hides("lines above", "\n// new\n\n" + PROJECT, (0, [], 5))
    hides("CRLF", PROJECT.replace("\n", "\r\n"), (0, [], 5))
    hides("other spaces", PROJECT.replace("gets(b);", "\tgets( b ) ;"), (0, [], 5))
    hides("renamed function", PROJECT.replace("int f(", "int h("), (2, ["unsafe_gets", "realloc_in_loop", "unreachable"], 2))
    hides("changed line", PROJECT.replace("gets(b);", "gets(b + 1);"), (2, ["unsafe_gets"], 4))
    hides("one more", PROJECT.replace("gets(b);", "gets(b);\ngets(b);"), (2, ["unsafe_gets"], 5))
    hides("fixed", PROJECT.replace("gets(b);", ""), (0, [], 4))
    hides("silenced", PROJECT.replace("gets(b);", "gets(b); // ciopt-ignore: unsafe_gets"), (0, [], 4))
    inner = "for(int j=0;j<n;j++)"
    hides("worse complexity", PROJECT.replace(inner, inner + inner.replace("j", "k")), (2, [], 4))
    double = PROJECT.replace("gets(b);", "gets(b);\ngets(b);gets(b);\ngets(b);")
    write("project/src/a b%.c", double)
    saved = save(project)
    check("equal findings are counted", b" 2 project/src/a b%.c: f: unsafe_gets\n" in saved, saved)
    hides("counted", None, (0, [], 8))
    hides("one fewer", PROJECT.replace("gets(b);", "gets(b);\ngets(b);gets(b);"), (0, [], 7))
    hides("one more than counted", double.replace("gets(b);gets", "gets(b);\ngets(b);gets"), (2, ["unsafe_gets"], 8))

    # A function that got better is still known; one that is as bad again too
    lines = QUADRATIC.replace("{int", "\n{int", 1)
    cubic = lines.replace(inner, inner + inner.replace("j", "k"))
    write("project/src/a b%.c", cubic)
    save(project)
    hides("known complexity", None, (0, [], 1))
    known_cubic = json.loads(run(project, "--baseline", known, "--threshold", "O(n)", "-f", "json").stdout)
    check("known complexity has no severity", known_cubic["files"][0]["functions"][0]["severity"] == "info")
    hides("better complexity", lines, (0, [], 1))
    hides("good complexity", LINEAR, (0, [], 0))

    write("project/src/a b%.c", PROJECT)
    here = save("a b%.c", cwd=os.path.dirname(project))
    check("same baseline from any directory", save(tmp + "/project") == here and save("project", cwd=tmp) == here)
    hides("other directory", None, (0, [], 5), "a b%.c", cwd=os.path.dirname(project))
    for form, args in {"terminal": b"Hidden by baseline : 5", "html": b"Hidden by baseline"}.items():
        page = os.path.join(tmp, "page.txt")
        exits(0, project, "--baseline", known, "--threshold", "O(n)", "-f", form, "-o", page)
        check(f"hidden count in {form}", args in open(page, "rb").read())
    check("no baseline, nothing hidden", json.loads(run(project, "-f", "json").stdout)["hidden_by_baseline"] == 0)

    entry = here.splitlines()[2]
    start = b"# ciopt baseline 1\n"
    for name, text, line in (
            ("empty", b"", 1), ("other file", b"int x;\n", 1), ("newer", b"# ciopt baseline 2\n", 1),
            ("no version", b"# ciopt baseline\n", 1), ("binary", start + b"\0\n", 2),
            ("conflict", start + b"<<<<<<< HEAD\n" + entry + b"\n", 2), ("cut", start + entry[:12], 2),
            ("no text", start + entry[:18], 2), ("no count", start + entry[:16] + b" x a", 2),
            ("zero", start + entry[:16] + b" 0 a", 2), ("huge", start + entry[:16] + b" 9999999999 a", 2),
            ("capitals", start + b"\n" + b"A" * 16 + b" 1 a", 3)):
        with open(known, "wb") as f:
            f.write(text)
        got = exits(1, linear, "--baseline", known)
        check(f"corrupt baseline: {name}", f"{known}:{line}: ".encode() in got.stderr and not got.stdout, got.stderr)
    for name, text in {"CRLF and byte order mark": b"\xef\xbb\xbf" + here.replace(b"\n", b"\r\n"),
                       "no last newline": here.rstrip(b"\n"), "entries twice": here + here[len(start):],
                       "comments": here.replace(b"\n", b"\n\n# x\n")}.items():
        with open(known, "wb") as f:
            f.write(text)
        hides(name, None, (0, [], 5))
    got = exits(1, linear, "--baseline", os.path.join(tmp, "none.txt"))
    check("missing baseline is named", b"none.txt" in got.stderr, got.stderr)
    exits(1, linear, "--baseline", os.path.join(tmp, "empty"))
    exits(1, linear, "--baseline")
    exits(1, linear, "--write-baseline")

    # Updating: findings that were hidden stay in the file
    save(project)
    write("project/src/a b%.c", PROJECT.replace("gets(b);", "gets(b);\ngets(b + 1);"))
    got = run(project, "--baseline", known, "--write-baseline", known, "--threshold", "O(n)")
    check("update shows what is new", got.returncode == 0 and got.stdout.count(b"Anti-Pattern") == 1, got.stdout)
    hides("updated", None, (0, [], 6))
    got = run(project, "--write-baseline", known, "-f", "json")
    check("report stays valid JSON", json.loads(got.stdout)["hidden_by_baseline"] == 0)
    before = open(known, "rb").read()
    exits(1, linear, os.path.join(tmp, "missing.c"), "--write-baseline", known)
    exits(1, linear, "--baseline", known, "-o", known)
    exits(1, linear, "--write-baseline", known, "-o", known)
    exits(1, linear, os.path.join(tmp, "bad only.c"), "--write-baseline", known)
    check("baseline is left alone", open(known, "rb").read() == before)
    exits(1, linear, "--write-baseline", linear)
    exits(1, linear, "--write-baseline", quadratic)     # not a baseline
    exits(1, linear, "--write-baseline", os.path.join(tmp, "no", "dir"))
    fresh = os.path.join(tmp, "fresh.txt")
    exits(1, linear, "--write-baseline", fresh, "-o", os.path.join(tmp, "empty", "..", "fresh.txt"))
    check("sources are left alone", open(linear).read() == LINEAR and open(quadratic).read() == QUADRATIC and
          not os.path.exists(fresh))
    exits(0, linear, "--write-baseline", fresh)
    exits(0, linear, "--baseline", fresh)
    write("settings.conf", "")
    exits(1, linear, "--config", os.path.join(tmp, "settings.conf"), "-o", os.path.join(tmp, "settings.conf"))
    if os.name == "posix":
        got = run(linear, "--write-baseline", "/dev/stdout", "-o", os.devnull)
        check("baseline to a pipe", got.returncode == 0 and got.stdout.startswith(b"# ciopt baseline 1\n"), got)
        odd = write("project/new\nline \u00e4.c", PROJECT)
        save(odd)
        hides("odd file name", None, (0, [], 5), odd)
        os.symlink(os.path.join(tmp, "project"), os.path.join(tmp, "alias"))
        hides("through a link", None, (0, [], 5), os.path.join(tmp, "alias", "new\nline \u00e4.c"))
    many = 5000
    big = write("big.c", "char *gets(char *);\nvoid f(char *b)\n{\n" + "".join(f"gets(b + {i});\n" for i in range(many)) + "}\n")
    save(big)
    hides("thousands of findings", None, (0, [], many), big)

    # A hidden complexity warning does not count for severity or totals
    rec = write("recursive.c", "int fib(int n){if(n<2)return n;return fib(n-1)+fib(n-2);}\n")
    rec_base = os.path.join(tmp, "recursive.base")
    exits(0, rec, "--threshold", "O(n)", "--write-baseline", rec_base)
    got = exits(0, rec, "--threshold", "O(n)", "--baseline", rec_base, "-f", "json")
    hidden_rec = json.loads(got.stdout)
    func = hidden_rec["files"][0]["functions"][0]
    check("hidden warning leaves no severity", func["severity"] == "info" and func["warnings"] == [], func)
    check("hidden warning leaves no total", hidden_rec["total_issues"] == 0 and
          hidden_rec["hidden_by_baseline"] == 1, hidden_rec)

    # Old findings are hidden while all present ones go to a new baseline
    old_base, new_base = os.path.join(tmp, "old.base"), os.path.join(tmp, "new.base")
    exits(0, project, "--threshold", "O(n)", "--write-baseline", old_base)
    write("project/src/a b%.c", PROJECT.replace("gets(b);", "gets(b);\ngets(b);"))
    got = exits(0, project, "--threshold", "O(n)", "--baseline", old_base,
                "--write-baseline", new_base, "-f", "json")
    report = json.loads(got.stdout)
    names = [item["name"] for f in report["files"] for fn in f["functions"]
             for item in fn["anti_patterns"]]
    check("both options hide old findings", names == ["unsafe_gets"] and
          report["hidden_by_baseline"] == 5, report)
    saved = open(new_base, "rb").read()
    check("both options write all present findings",
          saved.count(b"\n") == 7 and b" 2 project/src/a b%.c: f: unsafe_gets\n" in saved, saved)
    got = exits(0, project, "--threshold", "O(n)", "--baseline", new_base, "-f", "json")
    report = json.loads(got.stdout)
    check("new baseline hides everything", report["hidden_by_baseline"] == 6 and
          not report["files"][0]["functions"][0]["anti_patterns"], report)
    write("project/src/a b%.c", PROJECT)

    # exceeds_threshold in JSON agrees with the threshold, baseline and exit code
    cube_src = "int cube(int n){int s=0;" + "".join(
        f"for(int {v}=0;{v}<n;{v}++)" for v in "ijk") + "s++;return s;}\n"
    collatz_src = "int f(long n){int s=0; while(n!=1){ n=(n%2)?3*n+1:n/2; s++; } return s;}\n"
    for name, source, threshold, want, code in (
            ("linear at limit", LINEAR, "O(n^2)", False, 0),
            ("linear at own class", LINEAR, "O(n)", False, 0),
            ("quadratic at limit", QUADRATIC, "O(n^2)", False, 0),
            ("quadratic over", QUADRATIC, "O(n)", True, 2),
            ("cubic default", cube_src, None, True, 2),
            ("unknown", collatz_src, "O(1)", False, 0)):
        args = ["-f", "json"] + (["--threshold", threshold] if threshold else [])
        got = run(write(f"exceeds-{name}.c", source), *args)
        report = json.loads(got.stdout)
        funcs = [fn for f in report["files"] for fn in f["functions"]]
        check(f"exceeds_threshold: {name}",
              bool(funcs) and all(fn.get("exceeds_threshold") is want for fn in funcs)
              and got.returncode == code,
              f"got {[fn.get('exceeds_threshold') for fn in funcs]} exit {got.returncode}")
    got = run(rec, "--threshold", "O(n)", "-f", "json")
    check("exceeds_threshold: recursive over threshold is true",
          json.loads(got.stdout)["files"][0]["functions"][0]["exceeds_threshold"] is True
          and got.returncode == 2, got.stdout[:300])
    got = run(rec, "--threshold", "O(n)", "--baseline", rec_base, "-f", "json")
    report = json.loads(got.stdout)
    check("exceeds_threshold: hidden complexity is false",
          report["files"][0]["functions"][0]["exceeds_threshold"] is False
          and got.returncode == 0, report)
    got = run(linear, quadratic, "--threshold", "O(n)", "-f", "json")
    report = json.loads(got.stdout)
    flags = [fn["exceeds_threshold"] for f in report["files"] for fn in f["functions"]]
    check("exceeds_threshold: every function in every file", flags == [False, True] and
          got.returncode == 2, flags)

    # SARIF 2.1.0
    def sarif_doc(args, code=None, **kwargs):
        got = run(*args, "-f", "sarif", **kwargs)
        if code is not None:
            check(f"sarif exit {code}", got.returncode == code, got.stderr[:200])
        try:
            doc = json.loads(got.stdout)
        except Exception as error:
            check("sarif is JSON", False, f"{error} {got.stdout[:200]!r}")
            return got, None
        return got, doc

    def valid_sarif(name, doc, want_results=None):
        ok = isinstance(doc, dict) and doc.get("version") == "2.1.0" and \
            isinstance(doc.get("runs"), list) and len(doc["runs"]) == 1
        run_obj = doc["runs"][0] if ok else {}
        driver = run_obj.get("tool", {}).get("driver", {})
        rules = driver.get("rules", [])
        results = run_obj.get("results", [])
        ok = ok and driver.get("name") == "CiOpt" and driver.get("version") == "0.2.0" and \
            isinstance(driver.get("informationUri"), str) and driver["informationUri"] and \
            isinstance(rules, list) and isinstance(results, list)
        if want_results is not None:
            ok = ok and len(results) == want_results
        levels = {"error": 0, "warning": 1, "note": 2}
        last = -1
        used = {}
        for idx, result in enumerate(results):
            rule_id = result.get("ruleId")
            rule_index = result.get("ruleIndex")
            level = result.get("level")
            rule_ok = isinstance(rule_index, int) and 0 <= rule_index < len(rules) and \
                rules[rule_index].get("id") == rule_id
            if rule_id:
                used[rule_id] = True
            rule = rules[rule_index] if rule_ok else {}
            ok = ok and rule_ok and level in levels and \
                isinstance(result.get("message", {}).get("text"), str) and \
                len(result.get("locations", [])) == 1 and \
                isinstance(result.get("partialFingerprints"), dict) and \
                result["partialFingerprints"] and \
                rule.get("id") == rule_id and \
                isinstance(rule.get("shortDescription", {}).get("text"), str) and \
                rule["shortDescription"]["text"] and \
                isinstance(rule.get("help", {}).get("text"), str) and rule["help"]["text"] and \
                rule.get("defaultConfiguration", {}).get("level") in levels
            ok = ok and levels.get(level, -1) >= last
            last = levels.get(level, -1)
            loc = result.get("locations", [{}])[0]
            physical = loc.get("physicalLocation", {})
            artifact = physical.get("artifactLocation", {})
            region = physical.get("region", {})
            ok = ok and isinstance(artifact.get("uri"), str) and artifact["uri"] and \
                isinstance(region.get("startLine"), int) and region["startLine"] >= 1 and \
                "startColumn" not in region and "endColumn" not in region
            if not artifact.get("uri", "").startswith("file://"):
                ok = ok and artifact.get("uriBaseId") == "%SRCROOT%"
            for value in result.get("partialFingerprints", {}).values():
                ok = ok and isinstance(value, str) and \
                    re.fullmatch(r"[0-9a-f]{16}:[1-9][0-9]*", value) is not None
        ok = ok and all(rule.get("id") in used for rule in rules)
        check(f"sarif: {name}", ok, f"rules={rules[:2]} results={results[:2]}")

    # Structure, levels, messages and order
    got, doc = sarif_doc([project, "--threshold", "O(n)"], 2, cwd=tmp)
    valid_sarif("structure and order", doc)
    results = doc["runs"][0]["results"]
    by_rule = {r["ruleId"]: r for r in results}
    check("sarif: every level", {r["level"] for r in results} == {"error", "warning", "note"},
          [r["level"] for r in results])
    check("sarif: severity mapping", by_rule.get("unsafe_gets", {}).get("level") == "error" and
          by_rule.get("realloc_in_loop", {}).get("level") == "warning" and
          by_rule.get("unreachable", {}).get("level") == "note" and
          by_rule.get("complexity", {}).get("level") == "warning", by_rule.keys())
    check("sarif: call path in message",
          "EXTI0_IRQHandler -> xQueueSend" in by_rule["isr_unsafe_call"]["message"]["text"],
          by_rule["isr_unsafe_call"]["message"])
    artifact = by_rule["unsafe_gets"]["locations"][0]["physicalLocation"]["artifactLocation"]
    check("sarif: relative path encoded", artifact.get("uri") == "project/src/a%20b%25.c" and
          artifact.get("uriBaseId") == "%SRCROOT%", artifact)
    sarif_out = os.path.join(tmp, "report.sarif")
    got_out = run(project, "--threshold", "O(n)", "-f", "sarif", "-o", sarif_out, cwd=tmp)
    check("sarif: output file", got_out.returncode == 2 and
          json.loads(open(sarif_out, "rb").read())["version"] == "2.1.0", got_out.stderr)

    # Escaped file names, spaces, percent and non-ASCII
    names = "names"
    expected = ["names/sp ace % \u00e4.c", "names/caf\u00e9/\u0ba4\u0bae\u0bbf\u0bb4\u0bcd/na\u00efve.c"]
    finding_source = "char *gets(char *);\nvoid f(char *b){gets(b);}\n"
    for name in expected:
        write(name, finding_source)
    if os.name == "posix":
        quoted = 'names/qu"ote %.c'
        write(quoted, finding_source)
        expected.append(quoted)
    got, doc = sarif_doc([names], 2, cwd=tmp)
    uris = sorted((r["locations"][0]["physicalLocation"]["artifactLocation"]
                   for r in doc["runs"][0]["results"]), key=lambda a: a["uri"])
    pairs = sorted((a["uri"], urllib.parse.unquote(a["uri"])) for a in uris)
    check("sarif: strange names are encoded",
          len(uris) == len(expected) and
          all(a.get("uriBaseId") == "%SRCROOT%" for a in uris) and
          pairs == sorted((urllib.parse.quote(path, safe="/"), path) for path in expected),
          (pairs, expected))
    # A file outside the current directory gets an absolute file:// URI
    outside = write("outside/out.c", "char *gets(char *);\nvoid f(char *b){gets(b);}\n")
    got, doc = sarif_doc(["../outside/out.c"], 2, cwd=os.path.join(tmp, "names"))
    artifact = doc["runs"][0]["results"][0]["locations"][0]["physicalLocation"]["artifactLocation"]
    drive, absolute = os.path.splitdrive(os.path.realpath(outside))     # macOS links /var
    expected_uri = "file://" + ("/" + drive if drive else "") + \
        urllib.parse.quote(absolute.replace(os.sep, "/"), safe="/")
    check("sarif: file outside current directory", artifact.get("uri") == expected_uri and
          "uriBaseId" not in artifact, artifact)
    # Backslashes never appear in URIs
    check("sarif: forward slashes only",
          all("\\" not in r["locations"][0]["physicalLocation"]["artifactLocation"]["uri"]
              for r in doc["runs"][0]["results"]), doc["runs"][0]["results"][0])

    # Silenced and hidden findings do not appear; empty results are valid
    quiet = write("quiet_sarif.c", "char *gets(char *);\nvoid f(char *b){gets(b); // ciopt-ignore: unsafe_gets\n}\n")
    got, doc = sarif_doc([quiet], 0, cwd=tmp)
    valid_sarif("silenced finding", doc, 0)
    got, doc = sarif_doc(["linear.c"], 0, cwd=tmp)
    valid_sarif("empty result", doc, 0)
    sarif_base = os.path.join(tmp, "sarif.base")
    run(project, "--threshold", "O(n)", "--write-baseline", sarif_base, cwd=tmp)
    got, doc = sarif_doc([project, "--threshold", "O(n)", "--baseline", sarif_base], 0, cwd=tmp)
    valid_sarif("all findings hidden", doc, 0)
    invocations = doc["runs"][0].get("invocations", [])
    check("sarif: hidden count reported",
          invocations and invocations[0].get("properties", {}).get("hidden_by_baseline") == 5 and
          doc["runs"][0].get("properties", {}).get("hidden_by_baseline") == 5, invocations)
    write("project/src/a b%.c", PROJECT.replace("gets(b);", "gets(b);\ngets(b);"))
    got, doc = sarif_doc([project, "--threshold", "O(n)", "--baseline", sarif_base], 2, cwd=tmp)
    valid_sarif("new finding after baseline", doc, 1)
    check("sarif: hidden count with new finding",
          doc["runs"][0]["results"][0]["ruleId"] == "unsafe_gets" and
          doc["runs"][0]["invocations"][0]["properties"]["hidden_by_baseline"] == 5)
    write("project/src/a b%.c", PROJECT)

    # Equal findings are told apart, in the order of their lines
    with tempfile.TemporaryDirectory() as folder:
        line = "    for (int i = 0; i < n; i++) strcat(d, w[i]);\n"
        with open(os.path.join(folder, "same.c"), "w") as f:
            f.write("void f(char *d, char **w, int n) {\n" + line * 3 + "}\n")
        _, doc = sarif_doc(["same.c"], cwd=folder)
        found = [(x["locations"][0]["physicalLocation"]["region"]["startLine"],
                  x["partialFingerprints"]["primaryLocationLineHash"].split(":"))
                 for x in doc["runs"][0]["results"]]
        check("sarif: equal findings have different fingerprints",
              [(at, n) for at, (_, n) in found] == [(2, "1"), (3, "2"), (4, "3")] and
              len({h for _, (h, _) in found}) == 1, found)

    # Fingerprints match the baseline and survive lines moving
    fp_src = write("fp/src.c", "char *gets(char *);\nvoid f(char *b){gets(b);}\n")
    fp_base = os.path.join(tmp, "fp.base")
    run(fp_src, "--write-baseline", fp_base, cwd=tmp)
    baseline_line = open(fp_base, "rb").read().splitlines()[2]
    baseline_fp = baseline_line.split(b" ", 1)[0].decode()
    got, before = sarif_doc(["fp/src.c"], 2, cwd=tmp)
    before_results = before["runs"][0]["results"]
    write("fp/src.c", "\n// moved\n" + open(fp_src).read())
    got, after = sarif_doc(["fp/src.c"], 2, cwd=tmp)
    after_results = after["runs"][0]["results"]
    check("sarif: fingerprint matches baseline and lines move",
          len(before_results) == 1 and len(after_results) == 1 and
          list(before_results[0]["partialFingerprints"].values()) == [baseline_fp + ":1"] and
          after_results[0]["partialFingerprints"] == before_results[0]["partialFingerprints"] and
          after_results[0]["locations"][0]["physicalLocation"]["region"]["startLine"] ==
          before_results[0]["locations"][0]["physicalLocation"]["region"]["startLine"] + 2,
          (before_results, after_results, baseline_fp))
    fp2_src = write("fp2/src.c", finding_source)
    fp2_base = os.path.join(tmp, "fp2.base")
    got, doc = sarif_doc([fp2_src, "--write-baseline", fp2_base], 0)
    written_fp = open(fp2_base, "rb").read().splitlines()[2].split(b" ", 1)[0].decode()
    check("sarif: fingerprint uses write-baseline directory",
          list(doc["runs"][0]["results"][0]["partialFingerprints"].values()) == [written_fp + ":1"],
          (doc["runs"][0]["results"][0], written_fp))

    # Parse errors are invocation notifications, not results
    parse_bad = write("parse_bad.c", "int f(int n) { return n +; }\n")
    got, doc = sarif_doc([parse_bad], cwd=tmp)
    valid_sarif("parse errors", doc)
    notifications = doc["runs"][0].get("invocations", [{}])[0].get("toolExecutionNotifications", [])
    check("sarif: parse errors are notifications",
          notifications and any("syntax" in n.get("message", {}).get("text", "").lower() or
                                "line" in n.get("message", {}).get("text", "").lower()
                                for n in notifications) and
          all(r["ruleId"] != "parse_error" for r in doc["runs"][0]["results"]), notifications)

    # Thousands of results stay valid
    got, doc = sarif_doc(["big.c"], 2, cwd=tmp)
    valid_sarif("thousands of findings", doc, 5000)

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
                 "isr_slow_call", "blocking_in_critical", "task_returns",
                 "missing_volatile", "unreachable"):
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

# The whole corpus gives the same results with Windows line endings
with tempfile.TemporaryDirectory() as tmp:
    corpus = os.path.join(os.path.dirname(os.path.abspath(__file__)), "corpus")
    results = []
    for ending in (b"\n", b"\r\n"):
        count = 0
        for folder, _, names in os.walk(corpus):
            target = os.path.join(tmp, os.path.relpath(folder, corpus))
            os.makedirs(target, exist_ok=True)
            count += len(names)
            for name in names:
                with open(os.path.join(folder, name), "rb") as f:
                    text = f.read().replace(b"\r\n", b"\n").replace(b"\n", ending)
                with open(os.path.join(target, name), "wb") as f:
                    f.write(text)
        files = json.loads(run(tmp, "-f", "json").stdout)["files"]
        results.append({f["path"]: f["functions"] for f in files})
    different = [path for path in results[0] if results[0][path] != results[1].get(path)]
    check("line endings do not matter", len(results[0]) == count and not different, different)

print(f"=== CLI: {total - failed} passed, {failed} failed ===")
sys.exit(failed > 0)
