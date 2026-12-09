#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
TC="${TC:-0.5+0.01}"
GAMES="${GAMES:-400}"
make -s OUT=bilota-fuzz
out=$(run_fastchess -engine cmd=./bilota-fuzz name=a option.Threads=2 -engine cmd=./bilota-fuzz name=b \
  -rounds $((GAMES / 2)) -repeat 2>&1)
grep -E 'Crashed|illegal|disconnect' <<<"$out" | sort | uniq -c || true
if grep -qE 'Crashed: [1-9]|illegal|disconnect' <<<"$out"; then echo FAIL; exit 1; fi
echo "ok   $GAMES games, no crashes or illegal moves"
