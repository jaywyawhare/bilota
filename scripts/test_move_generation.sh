#!/usr/bin/env bash
set -euo pipefail
engine="${1:-./bilota}"
fail=0
while IFS='|' read -r pos depth want; do
  got=$(printf 'position %s\ngo perft %s\nquit\n' "$pos" "$depth" | "$engine" | awk '/^perft/{print $3}')
  if [ "$got" = "$want" ]; then echo "ok   $want  $pos"; else echo "FAIL got $got want $want  $pos"; fail=1; fi
done <<'POSITIONS'
startpos|5|4865609
fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1|4|4085603
fen 8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1|5|674624
fen r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1|5|15833292
fen rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8|4|2103487
POSITIONS
exit $fail
