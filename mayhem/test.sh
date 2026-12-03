#!/usr/bin/env bash
#
# mayhem/test.sh — run the known-answer self-test built by mayhem/build.sh
# (mayhem/harnesses/selftest.cpp): exact durations/seek times for .motion files, parsed and
# resolved runtime.ini entries, decoded/downmixed WAV samples and rejected malformed inputs.
# Upstream's own tests (tests/) drive a running simulator and cannot run headless here.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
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

EXPECTED=22
RUNNER="$SRC/mayhem/build/plain/selftest"
if [ ! -x "$RUNNER" ]; then
  echo "self-test runner missing: $RUNNER (run mayhem/build.sh)" >&2
  emit_ctrf "webots-selftest" 0 "$EXPECTED"
  exit 1
fi
out="$("$RUNNER" "$SRC" 2>/dev/null)"
echo "$out"
passed=$(grep -c '^PASS ' <<<"$out" || true)
failed=$(grep -c '^FAIL ' <<<"$out" || true)
# Any expected check that did not report counts as failed.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
emit_ctrf "webots-selftest" "$passed" "$failed"
