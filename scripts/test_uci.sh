#!/usr/bin/env bash
set -euo pipefail
engine="${1:-./bilota}"
fail=0
expect() {
  local name="$1" input="$2" pattern="$3" absent="${4:-}" done_pattern='^readyok' log out
  [[ "$input" == *go* ]] && done_pattern='^bestmove'
  log=$(mktemp)
  {
    printf '%s\nisready\n' "$input"
    for _ in $(seq 300); do
      grep -q "$done_pattern" "$log" && break
      sleep 0.1
    done
    echo quit
  } | "$engine" >"$log"
  out=$(cat "$log")
  rm -f "$log"
  if grep -qE "$pattern" <<<"$out" && { [[ -z "$absent" ]] || ! grep -qE "$absent" <<<"$out"; }; then echo "ok   $name"; else echo "FAIL $name"; fail=1; fi
}
expect "uci handshake" "uci" "^uciok"
expect "isready" "isready" "^readyok"
expect "options" $'setoption name Hash value 32\nsetoption name Threads value 2\nsetoption name Move Overhead value 80\nisready' "^readyok"
expect "mate in one" $'position fen r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4\ngo depth 6' "^bestmove h5f7"
expect "stalemate has no move" $'position fen 7k/5Q2/6K1/8/8/8/8/8 b - - 0 1\ngo depth 4' "^bestmove 0000"
expect "fifty-move rule" $'position fen 8/8/8/4k3/8/8/8/R3K3 w - - 99 120\ngo depth 6' "score cp 0 .*"
expect "perpetual check" $'position fen 7k/6p1/7p/8/8/rrr5/4QPPP/6K1 w - - 0 1\ngo depth 12' "score cp 0 "
expect "moves after startpos" $'position startpos moves e2e4 e7e5 g1f3 b8c6\ngo depth 5' "^bestmove [a-h][1-8][a-h][1-8]"
expect "node limit" $'position startpos\ngo nodes 20000' "^bestmove [a-h][1-8][a-h][1-8]"
expect "mate search" $'position fen r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4\ngo mate 1' "^bestmove h5f7"
expect "only legal move played at once" $'position fen 7k/8/8/8/8/8/6q1/7K w - - 0 1\ngo wtime 600000 btime 600000' "^bestmove h1g2" "^info depth 2 "
expect "multipv lines" $'setoption name MultiPV value 3\nposition startpos\ngo depth 8' "^info depth 8 multipv 3 score cp -?[0-9]+ "
expect "multipv capped by legal moves" $'setoption name MultiPV value 3\nposition fen 7k/8/8/8/8/8/6q1/7K w - - 0 1\ngo depth 4' "^bestmove h1g2" "multipv 2"
expect "multipv with searchmoves" $'setoption name MultiPV value 4\nposition startpos\ngo depth 6 searchmoves a2a3 h2h3' "^info depth 6 multipv 2 .* pv (a2a3|h2h3)" "multipv 3"
expect "limit strength caps nodes" $'setoption name UCI_LimitStrength value true\nsetoption name UCI_Elo value 1320\nposition startpos\ngo wtime 600000 btime 600000' "^bestmove [a-h][1-8][a-h][1-8]" "nodes [0-9]{5,} "
expect "limit strength off searches fully" $'setoption name UCI_LimitStrength value false\nposition startpos\ngo depth 10' "^info depth 10 score" "multipv"
expect "searchmoves" $'position startpos\ngo depth 6 searchmoves a2a3 h2h3' "^bestmove (a2a3|h2h3)"
expect "clear hash" $'setoption name Clear Hash\nposition startpos\ngo depth 4' "^bestmove [a-h][1-8][a-h][1-8]"
expect "illegal move reported" $'position startpos moves e2e4 e2e4' "^info string illegal move e2e4"
expect "bad option value reported" $'setoption name Hash value big' "^info string bad value"
expect "unknown option reported" $'setoption name Colour value 1' "^info string unknown option Colour"
expect "ponder option listed" "uci" "^option name Ponder type check default false"
expect "bestmove names a ponder move" $'position startpos\ngo depth 8' "^bestmove [a-h][1-8][a-h][1-8] ponder [a-h][1-8][a-h][1-8]"
expect "syzygy options listed" "uci" "^option name SyzygyPath type string default <empty>"
expect "syzygy options without tables" $'setoption name SyzygyPath value <empty>\nsetoption name SyzygyProbeDepth value 4\nsetoption name Syzygy50MoveRule value false\nsetoption name SyzygyProbeLimit value 5\nposition fen 8/8/8/4k3/8/8/8/KBN5 w - - 0 1\ngo depth 6' "tbhits 0 .*"
ponder_log=$(mktemp)
{ printf 'position startpos\ngo ponder wtime 200 btime 200\n'; sleep 1; cp "$ponder_log" "$ponder_log.before"; echo ponderhit; sleep 1; echo quit; } | "$engine" >"$ponder_log"
if ! grep -q '^bestmove' "$ponder_log.before" && grep -q '^bestmove' "$ponder_log"; then echo "ok   ponder waits for ponderhit"; else echo "FAIL ponder waits for ponderhit"; fail=1; fi
rm -f "$ponder_log" "$ponder_log.before"
port=$((20000 + RANDOM % 20000))
"$engine" listen "$port" 2>/dev/null &
server=$!
tcp_out=""
connected=0
for _ in $(seq 50); do
  if exec 3<>"/dev/tcp/127.0.0.1/$port"; then connected=1; break; fi 2>/dev/null
  sleep 0.2
done
if [[ $connected == 1 ]]; then
  printf 'uci\nquit\n' >&3
  while IFS= read -r -t 5 reply <&3; do tcp_out+="$reply"$'\n'; done
  exec 3<&-
fi
kill "$server" 2>/dev/null || true
wait "$server" 2>/dev/null || true
if grep -q '^uciok' <<<"$tcp_out"; then echo "ok   uci over tcp"; else echo "FAIL uci over tcp"; fail=1; fi
if [[ -n "${BILOTA_SYZYGY:-}" ]]; then
  tb="setoption name SyzygyPath value $BILOTA_SYZYGY"
  expect "syzygy path found" "$tb" "^info string found [1-9][0-9]* tablebases"
  expect "syzygy win score" "$tb"$'\nposition fen 8/8/8/4k3/8/8/8/KBN5 w - - 0 1\ngo depth 8' "score cp 30000 .*tbhits [1-9]"
  expect "syzygy loss score" "$tb"$'\nposition fen 4k3/8/8/8/8/8/8/4K2Q b - - 0 1\ngo depth 8' "score cp -30000 "
  expect "syzygy draw score" "$tb"$'\nposition fen 8/8/3k4/8/8/3K4/r7/7R w - - 0 1\ngo depth 8' "score cp 0 "
  expect "syzygy en passant win" "$tb"$'\nposition fen 8/8/6K1/k1Pp4/8/8/8/8 w - d6 0 1\ngo depth 8' "^bestmove c5d6"
  expect "syzygy cursed win is a draw" "$tb"$'\nposition fen 8/3N1k1N/8/7p/8/8/8/7K w - - 0 1\ngo depth 8' "score cp 1 "
  expect "syzygy cursed win without fifty-move rule" "$tb"$'\nsetoption name Syzygy50MoveRule value false\nposition fen 8/3N1k1N/8/7p/8/8/8/7K w - - 0 1\ngo depth 8' "score cp 30000 "
  expect "syzygy probe limit off" "$tb"$'\nsetoption name SyzygyProbeLimit value 0\nposition fen 8/8/8/4k3/8/8/8/KBN5 w - - 0 1\ngo depth 8' "tbhits 0 .*"
  wdl_only=$(mktemp -d)
  ln -s "$BILOTA_SYZYGY"/*.rtbw "$wdl_only"/
  expect "syzygy without DTZ files" "setoption name SyzygyPath value $wdl_only"$'\nposition fen 8/8/8/4k3/8/8/8/KBN5 w - - 0 1\ngo depth 8' "score cp 30000 "
  rm -rf "$wdl_only"
fi
exit $fail
