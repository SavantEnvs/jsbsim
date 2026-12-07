#!/usr/bin/env bash
#
# mayhem/test.sh — upstream's own test suite plus known-answer checks, run on the normal-flags
# build mayhem/build.sh left in build-tests/ (this script never compiles).
#
#  * ctest over build-tests/, as upstream CI does: the 21 CxxTest unit-test binaries and the
#    Python tests in tests/ (through the Cython module). One test is excluded, see CTEST_EXCLUDE.
#  * JSBSim CLI: each script below runs to completion and the property values its <notify>
#    events print must match mayhem/tests/expected/<script>.txt (relative tolerance 1e-4).
#    ball_drop is our own script (mayhem/tests/); the others are upstream's scripts/.
#  * AeromatiC++: each sample parameter file must regenerate exactly the aircraft files in
#    mayhem/tests/expected/aeromatic/<sample>/ (only the creation date and output-directory
#    comment lines are ignored).
# Regenerate the expected files with `mayhem/test.sh --update` after a deliberate change.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"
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

UPDATE=0; [ "${1:-}" = "--update" ] && UPDATE=1
# Excluded from ctest (counted as skipped):
#  * test_fpectl: python/fpectl/fpectlmodule.cpp's __clang__ branch of turnon_sigfpe() only calls
#    feraiseexcept() and never enables FP traps or installs the SIGFPE handler, so under clang (this
#    image's compiler) FloatingPointError can never be raised. Upstream runs it with gcc on Linux.
CTEST_EXCLUDE=(test_fpectl)
# telnetlib3 (TestInputSocket's telnet client) is not in Debian; the Dockerfile unpacks a pinned wheel.
export PYTHONPATH="/opt/toolchains/deps/telnetlib3-2.0.8${PYTHONPATH:+:$PYTHONPATH}"
JSBSIM="$SRC/build-tests/src/JSBSim"
AEROMATIC="$SRC/build-tests/utils/aeromatic++/aeromatic"
EXP="$SRC/mayhem/tests/expected"
[ -f "$SRC/build-tests/CTestTestfile.cmake" ] && [ -f "$SRC/build-tests/tests/CTestTestfile.cmake" ] \
  && [ -f "$SRC/build-tests/tests/unit_tests/CTestTestfile.cmake" ] \
  || { echo "build-tests/ has no ctest suite — run mayhem/build.sh first" >&2; emit_ctrf cmake-ctest 0 1; exit 1; }
for b in "$JSBSIM" "$AEROMATIC"; do
  [ -x "$b" ] || { echo "missing $b — run mayhem/build.sh first" >&2; emit_ctrf cmake-ctest 0 1; exit 1; }
done
WORK="$(mktemp -d "${TMPDIR:-/tmp}/jsbsim-test-XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
passed=0; failed=0
pass() { echo "PASS $1"; passed=$((passed + 1)); }
fail() { echo "FAIL $1${2:+: $2}"; failed=$((failed + 1)); }

# Compare "name = value" lines: same names in order, values within relative 1e-4.
compare_notify() {
  python3 -I - "$1" "$2" <<'PY'
import sys
def load(p):
    out = []
    for line in open(p):
        if " = " not in line: continue
        k, v = line.strip().rsplit(" = ", 1)
        out.append((k, float(v)))
    return out
got, exp = load(sys.argv[1]), load(sys.argv[2])
if not exp or len(got) != len(exp):
    sys.exit(f"{len(got)} values, expected {len(exp)}")
for (k1, v1), (k2, v2) in zip(got, exp):
    if k1 != k2 or abs(v1 - v2) > 1e-4 * max(1e-2, abs(v2)):
        sys.exit(f"{k1}={v1}, expected {k2}={v2}")
PY
}

# script-path:end-time
for spec in mayhem/tests/ball_drop.xml:0 scripts/737_cruise.xml:20 scripts/737_test.xml:20 scripts/x153.xml:20; do
  script="${spec%%:*}"; end="${spec##*:}"; name="$(basename "$script" .xml)"
  args=(--root="$SRC" --nohighlight --script="$SRC/$script")
  [ "$end" != 0 ] && args+=(--end="$end")
  log="$WORK/$name.log"
  if ! (cd "$WORK" && "$JSBSIM" "${args[@]}" > "$log" 2>&1); then
    fail "jsbsim/$name" "JSBSim exited non-zero"; tail -5 "$log"; continue
  fi
  grep -E '^    [][A-Za-z0-9_/.-]+ = [-+0-9.eE]+$' "$log" > "$WORK/$name.txt"
  if [ "$UPDATE" = 1 ]; then mkdir -p "$EXP"; cp "$WORK/$name.txt" "$EXP/$name.txt"; fi
  if msg=$(compare_notify "$WORK/$name.txt" "$EXP/$name.txt" 2>&1); then pass "jsbsim/$name"
  else fail "jsbsim/$name" "$msg"; fi
done

for sample in c172p F16 b747-100 SGS-1; do
  out="$WORK/aero-$sample"; mkdir -p "$out"
  # The first parameter is the output directory.
  sed "1s|.*|$out|" "utils/aeromatic++/samples/$sample.param" > "$WORK/$sample.param"
  if ! "$AEROMATIC" -i "$WORK/$sample.param" < /dev/null > "$WORK/$sample.log" 2>&1; then
    fail "aeromatic/$sample" "aeromatic exited non-zero"; continue
  fi
  find "$out" -type f -exec sed -i -e '/<filecreationdate>/d' -e '/Output directory  *:/d' {} +
  if [ "$UPDATE" = 1 ]; then rm -rf "$EXP/aeromatic/$sample"; mkdir -p "$EXP/aeromatic"; cp -r "$out" "$EXP/aeromatic/$sample"; fi
  if [ -z "$(find "$out" -type f)" ]; then fail "aeromatic/$sample" "no files generated"
  elif msg=$(diff -r "$out" "$EXP/aeromatic/$sample" 2>&1); then pass "aeromatic/$sample"
  else fail "aeromatic/$sample" "$(echo "$msg" | head -5)"; fi
done

# Upstream's suite. Per-test results come from ctest's JUnit report.
exclude_re="^($(IFS='|'; echo "${CTEST_EXCLUDE[*]}"))\$"
ctest --test-dir "$SRC/build-tests" --parallel "$MAYHEM_JOBS" --output-on-failure \
  -E "$exclude_re" --output-junit "$WORK/ctest-junit.xml"
ctest_rc=$?
if counts=$(python3 -I - "$WORK/ctest-junit.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
p = f = s = 0
for tc in ET.parse(sys.argv[1]).getroot().iter("testcase"):
    st = tc.get("status", "")
    if tc.find("failure") is not None or tc.find("error") is not None or st == "fail":
        f += 1; print("FAIL ctest/" + tc.get("name"), file=sys.stderr)
    elif tc.find("skipped") is not None or st in ("notrun", "disabled"):
        s += 1
    else:
        p += 1
if p + f + s == 0:
    sys.exit("no test cases in the ctest report")
print(p, f, s)
PY
); then
  read -r cp cf cs <<< "$counts"
  passed=$((passed + cp)); failed=$((failed + cf))
  skipped=$((cs + ${#CTEST_EXCLUDE[@]}))
  # A ctest failure the report missed still fails the run.
  [ "$ctest_rc" -ne 0 ] && [ "$cf" -eq 0 ] && failed=$((failed + 1))
else
  echo "ctest produced no usable report (rc=$ctest_rc)" >&2; failed=$((failed + 1)); skipped=0
fi

emit_ctrf cmake-ctest "$passed" "$failed" "$skipped"
