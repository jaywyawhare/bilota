set -euo pipefail
cd "$(dirname "$0")/.."
CORES=$(nproc 2>/dev/null || sysctl -n hw.ncpu)
CONC="${CONC:-$(( CORES > 2 ? CORES - 2 : 1 ))}"
ADJUDICATE=(-draw movenumber=40 movecount=8 score=10 -resign movecount=3 score=1000 twosided=true)

run_fastchess() {
  tools/fastchess/fastchess "$@" \
    -each tc="$TC" option.Hash=16 \
    -openings file=tools/books/8moves_v3.pgn format=pgn order=random \
    -concurrency "$CONC" -recover
}
