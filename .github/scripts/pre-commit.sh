#!/usr/bin/env bash
# The pre-commit hook: builds CiOpt on first use, then analyzes the given files.
# pre-commit keeps one copy of this repository for each version, and the program
# stays in it.
set -euo pipefail

case "$(uname -s)" in
    Linux|Darwin) ;;
    *)
        echo "The ciopt hook works on Linux and macOS only." >&2
        exit 1
        ;;
esac

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
program=$root/build/pre-commit/ciopt

if [ ! -x "$program" ]; then
    for tool in gcc make; do
        if ! command -v "$tool" > /dev/null; then
            echo "The ciopt hook builds CiOpt from source and needs $tool. Install it and try again." >&2
            exit 1
        fi
    done
    # Several hooks may start at once, so each builds in its own folder and
    # moves the finished program into place.
    folder=build/pre-commit.$$
    trap 'rm -rf "$root/$folder"' EXIT
    if ! output=$(make -j4 -C "$root" DEBUG=0 BUILDDIR="$folder" CLI_BIN="$folder/program" all 2>&1); then
        printf '%s\nThe ciopt hook could not build CiOpt.\n' "$output" >&2
        exit 1
    fi
    mkdir -p "$root/build/pre-commit"
    mv -f "$root/$folder/program" "$program"
fi

args=()
count=0
for arg in "$@"; do
    # A file name that looks like an option must not be read as one
    if [ "${arg#-}" != "$arg" ] && [ -e "$arg" ]; then
        arg="./$arg"
    fi
    args[$count]=$arg
    count=$((count + 1))
done

if [ "$count" -gt 0 ]; then
    "$program" analyze "${args[@]}"
else
    "$program" analyze
fi
