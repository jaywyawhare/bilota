# Architecture

Bilota reads UCI commands, searches the position with a multithreaded principal variation search, and scores leaves with an NNUE, keeping a tapered hand-written evaluation for tuning and tracing. The code is eight modules with one job each, listed below; the sections after the table walk through the board, search, evaluation, transposition table, tablebases and time management in that order.

| File | Holds |
|---|---|
| `src/board_tables.*` | types, move encoding, attack tables, magics, Zobrist keys |
| `src/position.*` | `Position`, make, move generation, SEE, `Game`, perft |
| `src/nnue.*` | embedded network, accumulator updates, output |
| `src/evaluation.*` | eval parameters `PARAMS`, `evaluate`, pawn hash entries |
| `src/transposition_table.*` | transposition table |
| `src/search.*` | time limits, tunables, `Searcher`, Lazy SMP |
| `src/syzygy.*` | Syzygy tablebase prober: WDL, DTZ, root move filter |
| `src/main.cpp` | UCI loop, bench, trace, params, listen, play |
| `src/uci_server.cpp` | TCP server that runs a session for one client at a time, behind `listen` and `play` |
| `ui/play.html` | the board page `play` serves, embedded in the binary |
| `src/self_test.*` | eval symmetry, incremental state, SEE and transposition table checks |

Headers only declare what other files use. Everything else stays `static` in its `.cpp`.

## Board

- Bitboards per color and piece type, plus a square-to-piece array.
- Sliding attacks come from magic bitboards built at startup.
- `Position` is copied for each move (copy-make). `make` returns false when the move leaves the king in check, so move generation stays pseudo-legal.
- Zobrist hashing keeps a full key and a pawn-only key up to date.
- Material and piece-square scores are updated incrementally in `addPiece` and `removePiece`.

## Search

`Searcher::iterate` runs iterative deepening with aspiration windows. Each thread has its own `Searcher`; all threads share the transposition table (Lazy SMP).

`negamax` is a principal variation search with:

- transposition table cutoffs and a stored static eval
- static eval corrected by a pawn-structure correction history
- razoring, reverse futility pruning, null move pruning, ProbCut
- internal iterative reduction when there is no TT move
- late move pruning, futility pruning, SEE pruning, history pruning
- singular extensions with multicut, check extensions
- late move reductions adjusted by history, killers, checks and the improving flag

`qsearch` searches captures until the position is quiet, and all evasions when in check.

Move ordering: TT move, good captures (by victim and capture history), queen promotions, two killers, then quiets by butterfly history plus 1-ply and 2-ply continuation history. Bad captures go last.

Search constants live in the `TUNE` table. Each one is also a UCI option so SPSA can tune it.

## Evaluation

Search uses the [NNUE](nnue.md). The hand-written eval below is kept for tuning and tracing.

A tapered score: midgame and endgame values blended by phase. Every weight is in the `PARAMS` array, indexed by the `P_*` enum, so the tuner can fit them all.

Terms:

- material and piece-square tables
- mobility per piece type, counted over safe squares
- king attack weight by attacker count, with and without queens; pawn shelter
- passed pawns (free and blocked), king distance to passers, unstoppable passers
- doubled and isolated pawns, cached in a per-thread pawn hash
- rooks on open and half-open files, bishop pair
- threats by pawns, minors and rooks, hanging pieces, king tropism
- mop-up toward the edge, and the right corner for KBNK
- tempo

`endgameScale` then scales the result: 0 for material that cannot win (KNK, KNNK), small for drawish material, and half for pure opposite-colored bishops.

## Transposition table

Buckets of four 16-byte entries. Each entry stores the key XOR the data, so a torn write from another thread never reads as a hit. Data holds the move, score, depth, bound, static eval and a 5-bit search generation. Replacement goes to the same position first, otherwise to the shallowest and oldest slot.

## Tablebases

`SyzygyPath` lists folders of Syzygy files. `initTablebases` only records which tables exist; each file is memory-mapped the first time a thread probes it, once, behind a `std::once_flag`.

- `probeWdl` gives win, cursed win, draw, blessed loss or loss. It searches captures first, since tables hold no en passant and may store any value where a capture is best.
- `probeDtz` gives the plies to the next capture or pawn move, searching one ply when a file only stores the other side to move.
- In `negamax`, a non-root node right after a capture or pawn move, with no castling rights and few enough pieces, is probed. Wins and losses score `TB_WIN_SCORE` less the ply, below the mate band; draws cut at once, wins and losses only when the bound allows.
- At the root, `probeRoot` keeps the moves that hold the best result, the lowest DTZ among wins, so the engine converts within the fifty-move rule. Without DTZ files it ranks root moves by WDL only.

## Time

For a sudden death clock, the base time is the remaining time divided by 20, plus 3/4 of the increment. The soft limit then grows or shrinks each iteration with best-move stability, score drops, and the share of nodes spent on the best move. A hard limit stops the search outright.
