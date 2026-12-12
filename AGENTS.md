# AGENTS.md

Guidance for AI coding agents working in this repository. Bilota is a UCI chess
engine in C++20 under `src/` (layout in `docs/architecture.md`). Keep changes small, match the
surrounding code, and prove every strength change with a match.

## Commands

- Build: `make`. The binary is `./bilota`; `./bilota bench` prints a node count and speed.
- Fast build: `make pgo` builds a profile-guided `./bilota` from a bench run; the bench node count must match `make`.
- Correctness: `make test` runs perft on standard positions, `scripts/test_uci.sh` (UCI handshake, options, mate, stalemate, fifty-move and perpetual-check draws) and `./bilota selftest` (eval symmetry, incremental state, SEE, transposition table; with `BILOTA_SYZYGY=<path>` also tablebase checks). Run it after any change to move generation, `make`, `Position`, or the UCI loop. `./scripts/stress_test.sh` plays fast games, one side with two threads, and fails on crashes or illegal moves.
- Sanitizers: `make debug` builds `bilota-debug` with address and undefined-behavior sanitizers and runs `make test` and bench on it. Run it after touching memory layout, the transposition table, or move generation.
- Conventions: `make check` fails on em dashes, `//` or `/* */` comments, and `#` comments in scripts. Run it before each commit.
- Docs: `make docs` builds the site from `docs/` with `mkdocs build --strict` (needs `mkdocs-material`); `mkdocs serve` previews it. Pushes to `docs/` deploy it to GitHub Pages.
- Tuning: `./scripts/generate_games.sh` plays self-play games into `datagen.pgn`; `python3 scripts/tune_eval.py [--freeze pst,danger] datagen.pgn tune_params.txt` fits the eval parameters (needs python `chess`, `numpy`, `scipy`). Its output is a `const Score PARAMS[PARAM_COUNT]` literal that replaces the one in `src/evaluation.cpp`. `./bilota params` and `./bilota trace` are the engine side of it. Labeled EPD (such as Zurichess `quiet-labeled.v7.epd` in `tools/data/`) works in place of PGN.
- NNUE: `python3 scripts/train_nnue.py <out.nnue> <data dir> [hidden] [epochs] [lambda]` trains on datagen records (lambda weights the search score against the game result; 1.0, score only, tested best) (needs `torch`, `numpy`) and writes the quantized net. Copy it to `nets/bilota.nnue`; the build embeds it, so `NNUE_HIDDEN` and `NNUE_BUCKETS` in `src/nnue.h` must match the net.
- Training data: `./bilota datagen <games> <seed> <file> [nodes]` plays self-play games at a fixed node count (8000 by default) and appends quiet positions as 28-byte records: occupancy, packed piece nibbles, white-relative score, result (0, 1, 2 for white) and side to move.
- Search tuning: search constants live in the `TUNE` table and are UCI spin options; `python3 scripts/tune_search.py [iterations] [tc]` tunes them with SPSA, resuming from `spsa_state.json`. Copy the final values into `TUNE` and prove them with `compare_versions.sh`.
- Strength: `./scripts/compare_versions.sh [ref]` plays the working tree against the `baseline` tag (or `ref`) until SPRT decides, writes `sprt-<commit>.log`, and appends a row to `results.md`. `TC`, `ELO0` and `ELO1` override the 5+0.05 time control and [0, 3] bounds; confirm big changes at `TC=20+0.2`. `./scripts/rate_vs_stockfish.sh` estimates Elo against limited Stockfish; `ENGINE=path` rates another binary. Both need `tools/` (fastchess and the opening book), which is not committed.

## Testing a change

- A change that should not alter search (refactor, speedup) must keep the `./bilota bench` node count identical. State the count before and after.
- A change that alters search or eval is kept only when `compare_versions.sh` ends with H1 accepted. Then commit it and move the tag: `git tag -f baseline`.
- Never tune or judge strength from a handful of games or a single position.

## Architecture rules

- Evaluation never searches and never reads search state. Search reads the eval only through `evaluate`, corrected by `Searcher::corrected`.
- Only `Position::make`, `Position::makeNullMove` and `Position::setFen` change a position. Search copies the position for each move (copy-make); there is no unmake.
- Threads share only the transposition table, `stopFlag` and the read-only tablebase files, each mapped once on first probe. Each `Searcher` owns its history tables, killers, pawn cache and correction history.
- Transposition table entries are written without locks; `probe` rejects torn entries by checking `keyXorData ^ data`. Keep that check when changing the entry layout.
- The tuners see the engine only through `./bilota params`, `./bilota trace` and the UCI spin options. Keep those outputs stable or update the tuners in the same commit.

Where things live: `board_tables` holds types, move encoding, attack tables, magics and Zobrist keys; `position` the board, move generation, SEE and perft; `evaluation` the `PARAMS` array and `evaluate`; `nnue` the embedded network, its accumulator updates and output; `transposition_table` the shared table; `search` time limits, the `TUNE` table, `Searcher` and Lazy SMP; `syzygy` the tablebase prober; `main.cpp` the UCI loop and the `bench`, `params`, `trace`, `selftest`, `listen` and `play` modes; `uci_server` the TCP server behind `listen` and `play`; `ui/play.html` the board page `play` serves, embedded at build time and driven through the `state` command; `self_test` the engine self-checks.

## Conventions

- Put doc comments only on functions and methods, in doxygen form: a one-line summary, then `@param <name> (<type>) <few words>` and `@return (<type>) <few words>`. Thin one-line accessors and pass-throughs take none.
- Do not write any other comment: no narration, banners, TODOs, or commented-out code. If code needs a comment, rename or extract instead.
- Do not use em dashes anywhere, in code or prose.
- Name things for what they hold: whole words (`moves`, `ttDepth`, `kingSquare`), not two-letter abbreviations; loop indices and `us`/`them` are fine. Constants and tables are `UPPER_CASE`, types `PascalCase`, everything else `camelCase`.
- Reuse before adding. `legalMoves`, `pieceAttacks`, `Position::captured`, `Position::attackersTo`, `Position::see`, `Searcher::quietScore`, `Searcher::updateQuiet`, `Searcher::updateCapture`, `Searcher::push`, `Searcher::onCutoff`, `pawnInfo`, `Position::nonPawnMaterial`, `evaluate`, `addTerm`, `distance`, `squareColor`, `halve`, `msSince`, `setLimits`, `totalNodes`, `Game::set`, and `run_fastchess` in `scripts/common.sh` already exist; do not write a second version of any of them.
- A header declares only what other files use; keep the rest `static` in its `.cpp`. Hot helpers stay `inline` in headers, and `-flto` inlines across files.
- `Position::attacked` stays separate from `Position::attackersTo` on purpose: it short-circuits on the hot legality path.
- Search margins and reductions live only in the `TUNE` table, read with `tuned(T_*)`; add new ones there so SPSA sees them.
- Eval weights live only in the `PARAMS` array, indexed by the `P_*` enum and accumulated with `addTerm`; give a new term a starting value in `PARAMS` so the tuner sees it.
- Scripts, including `tune_search.py`, go through `scripts/common.sh` for the repo root, concurrency, the shared fastchess arguments, and the `ADJUDICATE` draw and resign rules.
- Edit a script that a running match may still read by writing a new file and renaming it over the old one.

## Roadmap

Keep `roadmap.md` current: when a change is committed, a match ends, or the plan changes, move its item and record the result in the same commit.

## Commits

Use short, one-line commit messages.

## Do not

- Do not add a dependency beyond the C++ standard library.
- Do not commit `tools/`, binaries, PGNs, or logs.
- Do not add em dashes or comments other than function doc comments.
