#!/usr/bin/env bash
# mayhem/test.sh — RUNS the known-answer self-test built by build.sh (request JSON parse, safetensors
# header parse, WAV roundtrip/resample, MP3 encode->decode energy). Passes only on explicit PASS lines.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

RUNNER=/mayhem/mayhem-selftest
[ -x "$RUNNER" ] || { echo "missing $RUNNER (build.sh bug)" >&2; emit_ctrf mayhem-selftest 0 1; exit 1; }
out=$("$RUNNER" 2>/dev/null); rc=$?
echo "$out"
passed=$(grep -c '^PASS ' <<<"$out"); failed=$(grep -c '^FAIL ' <<<"$out")
# a run that did not reach its DONE line (crash, no-op) is a failure too
grep -q '^DONE failures=0$' <<<"$out" || failed=$((failed + 1))
[ "$rc" -eq 0 ] || failed=$((failed + 1))
emit_ctrf mayhem-selftest "$passed" "$failed" 0
