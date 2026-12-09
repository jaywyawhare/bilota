#!/usr/bin/env bash
set -euo pipefail
engine="${1:-./bilota}"
fail=0
expect() {
  local name="$1" input="$2" pattern="$3"
  local out="" line
  coproc ENG { "$engine"; }
  printf '%s\nisready\n' "$input" >&"${ENG[1]}"
  while IFS= read -r -t 30 line <&"${ENG[0]}"; do
    out+="$line"$'\n'
    [[ "$line" == bestmove* || ( "$input" != *go* && "$line" == readyok ) ]] && break
  done
  echo quit >&"${ENG[1]}"
  wait "$ENG_PID" 2>/dev/null || true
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
