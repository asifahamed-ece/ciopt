#!/usr/bin/env bash
# Tests pre-commit.sh with a small script in place of make.
set -euo pipefail

scripts=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
mkdir -p "$folder/hook repo/.github/scripts" "$folder/bin" "$folder/project"
cp "$scripts/pre-commit.sh" "$folder/hook repo/.github/scripts/"
hook="$folder/hook repo/.github/scripts/pre-commit.sh"
cd "$folder/project"
touch -- -x.c a.c

# Writes down its arguments and "builds" a program that prints its own
cat > "$folder/bin/make" <<'STUB'
#!/usr/bin/env bash
printf '%s\n' "$@" > "$MAKE_CALL"
for arg in "$@"; do
    case $arg in CLI_BIN=*) program=${arg#CLI_BIN=} ;; -C) next=1 ;; *) if [ -n "${next:-}" ]; then root=$arg next=; fi ;; esac
done
mkdir -p "$(dirname "$root/$program")"
printf '#!/usr/bin/env bash\nprintf "%%s|" "$@"\n' > "$root/$program"
chmod +x "$root/$program"
STUB
printf '#!/usr/bin/env bash\necho "${SYSTEM:-Linux}"\n' > "$folder/bin/uname"
printf '#!/usr/bin/env bash\n' > "$folder/bin/gcc"
chmod +x "$folder"/bin/*
export PATH="$folder/bin:$PATH" MAKE_CALL="$folder/make-call"

failures=0
expect() {
    if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAILED: $1: $2"; failures=$((failures + 1)); fi
}

status=0
output=$(SYSTEM=MINGW64_NT-10.0 "$hook" a.c 2>&1) || status=$?
expect "Windows is refused" "$status $output" "1 The ciopt hook works on Linux and macOS only."
[ ! -e "$MAKE_CALL" ] || expect "Windows does not build" built "not built"

expect "options stay, files that look like options do not" \
    "$("$hook" --threshold 'O(n)' -x.c a.c)" 'analyze|--threshold|O(n)|./-x.c|a.c|'
expect "always a release build" "$(grep -x 'DEBUG=0' "$MAKE_CALL")" "DEBUG=0"
rm "$MAKE_CALL"
expect "no arguments" "$("$hook")" 'analyze|'
[ ! -e "$MAKE_CALL" ] || expect "builds once" "built again" "built once"

[ "$failures" = 0 ]
