#!/usr/bin/env sh
# Tanglish regression runner (POSIX shell).
# Usage: sh tests/run.sh
# Requires a built compiler at the repo root (tanglishc or tanglishc.exe).
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [ -x "$ROOT/tanglishc" ]; then
    CC="$ROOT/tanglishc"
elif [ -x "$ROOT/tanglishc.exe" ]; then
    CC="$ROOT/tanglishc.exe"
else
    echo "compiler not found; build it first (see README)." >&2
    exit 1
fi

CASES="$ROOT/tests/cases"
pass=0
fail=0
TMP="${TMPDIR:-/tmp}"

for tl in "$CASES"/*.tl; do
    [ -e "$tl" ] || continue
    name=$(basename "$tl" .tl)
    exe="$TMP/tl_test_$name"
    if ! "$CC" "$tl" -o "$exe" --emit=exe >/dev/null 2>&1; then
        echo "FAIL $name (compile)"
        fail=$((fail + 1))
        continue
    fi
    actual=$("$exe" 2>&1)
    expected_file="$CASES/$name.out"
    if [ -f "$expected_file" ]; then
        expected=$(cat "$expected_file")
    else
        expected=""
    fi
    if [ "$actual" = "$expected" ]; then
        echo "ok   $name"
        pass=$((pass + 1))
    else
        echo "FAIL $name"
        echo "  expected: [$expected]"
        echo "  actual:   [$actual]"
        fail=$((fail + 1))
    fi
    rm -f "$exe"
done

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
