#!/usr/bin/env bash
set -euo pipefail
engine="${1:-./bilota}"
fail=0
expect() {
  local name="$1" input="$2" pattern="$3" done_pattern='^readyok' dir out
  [[ "$input" == *go* ]] && done_pattern='^bestmove'
  dir=$(mktemp -d)
  mkfifo "$dir/in"
  "$engine" <"$dir/in" >"$dir/out" &
  local pid=$!
  exec 3>"$dir/in"
  printf '%s\nisready\n' "$input" >&3
  for _ in $(seq 300); do
    grep -q "$done_pattern" "$dir/out" && break
    sleep 0.1
  done
  echo quit >&3
  exec 3>&-
  wait "$pid" 2>/dev/null || true
  out=$(cat "$dir/out")
  rm -rf "$dir"
  if grep -qE "$pattern" <<<"$out"; then echo "ok   $name"; else echo "FAIL $name"; fail=1; fi
}
expect "uci handshake" "uci" "^uciok"
expect "isready" "isready" "^readyok"
expect "options" $'setoption name Hash value 32\nsetoption name Threads value 2\nsetoption name Move Overhead value 80\nisready' "^readyok"
expect "mate in one" $'position fen r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4\ngo depth 6' "^bestmove h5f7"
expect "stalemate has no move" $'position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo depth 4' "^bestmove 0000"
expect "fifty-move rule" $'position fen 8/8/8/4k3/8/8/8/R3K3 w - - 99 120\ngo depth 6' "score cp 0 .*"
expect "perpetual check" $'position fen 7k/6p1/7p/8/8/rrr5/4QPPP/6K1 w - - 0 1\ngo depth 12' "score cp 0 "
expect "moves after startpos" $'position startpos moves e2e4 e7e5 g1f3 b8c6\ngo depth 5' "^bestmove [a-h][1-8][a-h][1-8]"
exit $fail
