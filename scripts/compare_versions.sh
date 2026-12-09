#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
BASE_REF="${1:-baseline}"
TC="${TC:-5+0.05}"
ELO0="${ELO0:-0}"
ELO1="${ELO1:-3}"
tmp=$(mktemp -d)
git archive "$BASE_REF" | tar -x -C "$tmp"
make -s -C "$tmp" OUT=bilota-base && cp "$tmp/bilota-base" .
make -s OUT=bilota-dev
log="sprt-$(git rev-parse --short HEAD).log"
run_fastchess -engine cmd=./bilota-dev name=dev -engine cmd=./bilota-base name=base \
  -sprt elo0="$ELO0" elo1="$ELO1" alpha=0.05 beta=0.05 model=normalized \
  -rounds 20000 -repeat -ratinginterval 50 "${ADJUDICATE[@]}" -pgnout file=sprt.pgn | tee "$log"
last() { grep "^$1:" "$log" | tail -1 | cut -d, -f1 | sed "s/$1: //"; }
elo=$(last Elo)
games=$(last Games)
verdict=$(grep -o 'H[01] was accepted' "$log" | tail -1 || true)
printf '| %s | %s | %s | %s | %s | [%s, %s] | %s | %s | %s |\n' "$(date +%F)" "$(git rev-parse --short HEAD)" \
  "$(git log -1 --format=%s)" "$BASE_REF" "$TC" "$ELO0" "$ELO1" "$elo" "$games" "${verdict:-stopped}" >> results.md
