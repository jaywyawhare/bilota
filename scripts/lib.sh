set -euo pipefail
cd "$(dirname "$0")/.."
CONC="${CONC:-$(( $(sysctl -n hw.ncpu) - 2 ))}"
ADJUDICATE=(-draw movenumber=40 movecount=8 score=10 -resign movecount=3 score=1000 twosided=true)

run_fastchess() {
  tools/fastchess/fastchess "$@" \
    -each tc="$TC" option.Hash=16 \
    -openings file=tools/books/8moves_v3.pgn format=pgn order=random \
    -concurrency "$CONC" -recover
}
