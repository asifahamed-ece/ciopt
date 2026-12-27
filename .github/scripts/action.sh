#!/usr/bin/env bash
# Runs the GitHub Action in action.yml: downloads CiOpt, checks it and runs it.
# Must work with bash 3.2 (macOS) and Git Bash (Windows).
set -euo pipefail

fail() {
    echo "::error title=CiOpt::$1"
    exit 1
}

single_line() {
    case "$2" in
        *$'\n'*|*$'\r'*) fail "$1 must be a single line" ;;
    esac
}

single_line version "$INPUT_VERSION"
single_line threshold "$INPUT_THRESHOLD"
single_line config "$INPUT_CONFIG"
single_line baseline "$INPUT_BASELINE"
single_line sarif-file "$INPUT_SARIF_FILE"
single_line fail-on-findings "$INPUT_FAIL_ON_FINDINGS"

case "$RUNNER_OS-$RUNNER_ARCH" in
    Linux-X64)   asset=ciopt-linux-x64 ;;
    Linux-ARM64) asset=ciopt-linux-arm64 ;;
    macOS-X64)   asset=ciopt-darwin-x64 ;;
    macOS-ARM64) asset=ciopt-darwin-arm64 ;;
    Windows-X64) asset=ciopt-win32-x64.exe ;;
    *) fail "There is no CiOpt program for $RUNNER_OS on $RUNNER_ARCH" ;;
esac

case "$INPUT_FAIL_ON_FINDINGS" in
    true|false) ;;
    *) fail "fail-on-findings must be true or false" ;;
esac

# The tests set CIOPT_RELEASES to a local folder
releases=${CIOPT_RELEASES:-https://github.com/asifahamed-ece/ciopt/releases}
version=${INPUT_VERSION#v}
case "$version" in
    latest) url=$releases/latest/download ;;
    ''|*[!0-9A-Za-z.-]*) fail "version must be 'latest' or a release such as 0.4.0" ;;
    *) url=$releases/download/v$version ;;
esac

temp=$RUNNER_TEMP
if command -v cygpath > /dev/null; then temp=$(cygpath -m "$temp"); fi
folder=$(mktemp -d "$temp/ciopt.XXXXXX")
trap 'rm -rf "$folder"' EXIT

for file in "$asset" SHA256SUMS; do
    curl --fail --silent --show-error --location --retry 3 --output "$folder/$file" "$url/$file" ||
        fail "Cannot download $url/$file"
done

# Read from standard input, so that the file name cannot change the output
sha256() {
    if command -v sha256sum > /dev/null; then sha256sum; else shasum -a 256; fi
}
expected=$(awk -v name="$asset" '{ sub(/^\*/, "", $2) } $2 == name { print $1; exit }' "$folder/SHA256SUMS")
actual=$(sha256 < "$folder/$asset")
actual=${actual%% *}
[ -n "$expected" ] || fail "SHA256SUMS does not list $asset"
[ "$actual" = "$expected" ] || fail "The checksum of $asset is wrong"
chmod +x "$folder/$asset"

options=(analyze)
if [ -n "$INPUT_THRESHOLD" ]; then options+=(--threshold "$INPUT_THRESHOLD"); fi
if [ -n "$INPUT_CONFIG" ]; then options+=(--config "$INPUT_CONFIG"); fi
if [ -n "$INPUT_BASELINE" ]; then options+=(--baseline "$INPUT_BASELINE"); fi

# bash 3.2 on macOS does not trim \r with IFS
return_character=$'\r'
lines=${INPUT_PATHS//$return_character/}
paths=()
while IFS=$' \t' read -r path || [ -n "$path" ]; do
    if [ -n "$path" ]; then paths+=("$path"); fi
done <<< "$lines"
[ ${#paths[@]} -gt 0 ] || fail "paths is empty"

new_token() {
    local token=
    if [ -r /dev/urandom ]; then
        token=$(LC_ALL=C od -An -N16 -tx1 /dev/urandom | tr -d ' \n')
    fi
    if [ -z "$token" ]; then
        token=$(printf '%04d%04d%04d%04d' "$RANDOM" "$RANDOM" "$RANDOM" "$RANDOM")
    fi
    printf '%s\n' "$token"
}

# Engine output can contain a file name that looks like a workflow command
run_engine() {
    local token status=0
    token=$(new_token)
    printf '::stop-commands::%s\n' "$token"
    if "$folder/$asset" "$@"; then
        status=0
    else
        status=$?
    fi
    printf '\n::%s::\n' "$token"
    return "$status"
}

status=0
if [ -n "$INPUT_SARIF_FILE" ]; then
    mkdir -p "$(dirname "$INPUT_SARIF_FILE")"
    run_engine "${options[@]}" --format sarif --output "$INPUT_SARIF_FILE" -- "${paths[@]}" || status=$?
    case $status in
        0|2) echo "sarif-file=$INPUT_SARIF_FILE" >> "$GITHUB_OUTPUT" ;;
    esac
fi
# Run again for the log: without it a failed step would not say what was found
case $status in
    0|2)
        status=0
        run_engine "${options[@]}" -- "${paths[@]}" || status=$?
        ;;
esac
echo "exit-code=$status" >> "$GITHUB_OUTPUT"

case $status in
    0) ;;
    2)
        if [ "$INPUT_FAIL_ON_FINDINGS" = true ]; then
            fail "Critical findings, or a function over the threshold. See the log."
        fi
        echo "::warning title=CiOpt::Critical findings, or a function over the threshold. See the log."
        ;;
    *) fail "The analysis failed with exit code $status" ;;
esac
