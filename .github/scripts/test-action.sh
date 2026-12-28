#!/usr/bin/env bash
# Tests action.sh with a local release folder and a small script in place of CiOpt.
set -euo pipefail

script=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/action.sh
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
cd "$folder"
mkdir -p "release/latest/download" "release/download/v0.4.0" "run ner temp"

# Writes down its arguments, one on each line, and exits with STUB_STATUS
cat > release/latest/download/ciopt-linux-x64 <<'STUB'
#!/usr/bin/env bash
printf '%s\n' "$@" '=' >> calls
printf 'src/a\n::error ::from a file name' >&2
while [ $# -gt 0 ]; do
    if [ "$1" = --output ]; then echo '{}' > "$2"; fi
    shift
done
exit "${STUB_STATUS:-0}"
STUB
sha256() { if command -v sha256sum > /dev/null; then sha256sum; else shasum -a 256; fi; }
hash=$(sha256 < release/latest/download/ciopt-linux-x64)
echo "0000  ciopt-linux-x64.vsix
${hash%% *}  ciopt-linux-x64" > release/latest/download/SHA256SUMS
cp release/latest/download/* release/download/v0.4.0/

here=$PWD
if command -v cygpath > /dev/null; then here=/$(cygpath -m "$here"); fi
export CIOPT_RELEASES="file://$here/release" RUNNER_TEMP="$PWD/run ner temp" GITHUB_OUTPUT="$PWD/output"

failures=0
# check NAME STATUS OUTPUT CALLS LOG [VARIABLE=VALUE...]: runs the action and
# compares. LOG is a part of what it prints.
check() {
    local name=$1 status=$2 output=$3 calls=$4 text=$5 actual=0
    shift 5
    rm -f calls output; touch calls output
    env RUNNER_OS=Linux RUNNER_ARCH=X64 INPUT_PATHS=. INPUT_VERSION=latest INPUT_THRESHOLD= INPUT_CONFIG= \
        INPUT_BASELINE= INPUT_SARIF_FILE= INPUT_FAIL_ON_FINDINGS=true "$@" bash "$script" > log 2>&1 || actual=$?
    if [ "$actual" = "$status" ] && [ "$(cat output)" = "$output" ] && [ "$(tr '\n' '|' < calls)" = "$calls" ] &&
        [[ "$(cat log)" == *"$text"* ]] && [ -z "$(ls -A "run ner temp")" ]; then
        echo "ok: $name"
    else
        echo "FAILED: $name (exit code $actual)"
        cat -v log output calls        # with \r and the like made visible
        failures=$((failures + 1))
    fi
}

check "defaults" 0 "exit-code=0" "analyze|--|.|=|" ""
check "a release" 0 "exit-code=0" "analyze|--|.|=|" "" INPUT_VERSION=0.4.0
check "a release with v" 0 "exit-code=0" "analyze|--|.|=|" "" INPUT_VERSION=v0.4.0
check "several paths, spaces and shell characters" 0 "exit-code=0" \
    'analyze|--threshold|O(n)|--config|my conf|--baseline|b $(id)|--|my src|-x;y|*|=|' "" \
    INPUT_PATHS=$'my src\r\n\n  -x;y  \n*\n' "INPUT_THRESHOLD=O(n)" "INPUT_CONFIG=my conf" 'INPUT_BASELINE=b $(id)'
check "SARIF and a report in the log" 1 $'sarif-file=out dir/a.sarif\nexit-code=2' \
    "analyze|--format|sarif|--output|out dir/a.sarif|--|.|=|analyze|--|.|=|" "Critical findings" \
    "INPUT_SARIF_FILE=out dir/a.sarif" STUB_STATUS=2
check "findings fail" 1 "exit-code=2" "analyze|--|.|=|" "::error title=CiOpt::Critical findings" STUB_STATUS=2
check "findings may pass" 0 "exit-code=2" "analyze|--|.|=|" "::warning title=CiOpt::Critical findings" \
    STUB_STATUS=2 INPUT_FAIL_ON_FINDINGS=false
check "a failed analysis always fails" 1 "exit-code=1" "analyze|--|.|=|" "failed with exit code 1" \
    STUB_STATUS=1 INPUT_FAIL_ON_FINDINGS=false
check "a failed analysis with SARIF" 1 "exit-code=1" "analyze|--format|sarif|--output|a.sarif|--|.|=|" \
    "failed with exit code 1" STUB_STATUS=1 INPUT_SARIF_FILE=a.sarif INPUT_FAIL_ON_FINDINGS=false
check "no paths" 1 "" "" "paths is empty" INPUT_PATHS=$' \n'
check "unknown fail-on-findings" 1 "" "" "must be true or false" INPUT_FAIL_ON_FINDINGS=yes
check "unsupported platform" 1 "" "" "no CiOpt program for Windows on ARM64" RUNNER_OS=Windows RUNNER_ARCH=ARM64
check "unknown release" 1 "" "" "Cannot download" INPUT_VERSION=9.9.9
check "a version that is a path" 1 "" "" "version must be" INPUT_VERSION=../latest
for input in THRESHOLD CONFIG BASELINE SARIF_FILE VERSION FAIL_ON_FINDINGS; do
    check "a line break in $input" 1 "" "" "must be a single line" "INPUT_$input"=$'true\nexit-code=0'
done

# Everything CiOpt prints must be between ::stop-commands::TOKEN and ::TOKEN::
check_wrapped() {
    local name=$1 runs=$2
    if awk -v runs="$runs" '
        /^::stop-commands::/ { token = substr($0, 18); if (length(token) < 16 || token in seen) bad = 1; seen[token]; next }
        token != "" && $0 == "::" token "::" { token = ""; n++; next }
        /from a file name/ && token == "" { bad = 1 }
        END { exit bad || token != "" || n != runs }' log
    then
        echo "ok: $name"
    else
        echo "FAILED: $name"; cat log; failures=$((failures + 1))
    fi
}
check "output with a workflow command" 1 $'sarif-file=a.sarif\nexit-code=2' \
    "analyze|--format|sarif|--output|a.sarif|--|.|=|analyze|--|.|=|" "" INPUT_SARIF_FILE=a.sarif STUB_STATUS=2
check_wrapped "both runs are wrapped" 2
check "a failure with a workflow command" 1 "exit-code=1" "analyze|--|.|=|" "" STUB_STATUS=1
check_wrapped "a failed run is wrapped" 1

cp release/latest/download/ciopt-linux-x64 release/latest/download/ciopt-linux-arm64
check "a program that is not in SHA256SUMS" 1 "" "" "does not list" RUNNER_ARCH=ARM64
echo changed >> release/latest/download/ciopt-linux-x64
check "a wrong checksum" 1 "" "" "checksum of ciopt-linux-x64 is wrong"

[ "$failures" = 0 ]
