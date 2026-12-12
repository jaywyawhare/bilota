# Roadmap

Where Bilota stands, what is being tested, and what comes next. Update it whenever a change is committed, a match ends, or the plan changes. Match numbers live in `results.md`; this file tracks the plan.

## Strength so far

| Stage | Result | Rating vs Stockfish (10+0.1) |
|---|---|---|
| v0 baseline engine | | about 2575 |
| A: SEE ordering and pruning, qsearch evasions, time fixes | +45.7 Elo, H1 | |
| B: mobility, king attack and shelter, pawn structure, rook files | +89 Elo, H1 | about 2660 after A and B |
| C: continuation history, singular extensions, TT static eval | +22.8 Elo, H1 | about 2697 |
| D: full Texel tune on own games | -192 Elo, H0, reverted | |
| E: Texel tune of non-PST terms | stopped, untested | |
| S1: time management by best-move stability, score drop, node share | +24.6 Elo, H1 | |
| S2 to S8 combined (2+0.02) | +128 Elo, H1 | |
| S9: eval Texel-tuned on Zurichess quiet-labeled (2+0.02) | +39 Elo, H1 | about 2920 ± 34 (400 games vs SF 19 at 2600 to 3190) |
| R1: non-pawn and move correction history, threat-aware quiet ordering, 3/4 history aging (2+0.02) | +26.9 Elo, H1 | |
| R2: capture history by defended destination, victim-value capture order (2+0.02) | -8.4 Elo, H0, dropped | |
| R3: eval-difference history update (2+0.02) | +14.6 Elo, H1 | |
| R4, R5: deeper continuation plies, pawn and low-ply history (2+0.02) | +2.1, +0.9 Elo, stopped, dropped | |
| R6: qsearch results stored in the hash table (2+0.02) | +13.3 Elo, H1 | |
| R7: minor and major piece correction history (2+0.02) | +13.7 Elo, H1 | |
| R8: shallower search after alpha is raised, more reduction after child cutoffs and noisy hash moves, decaying quiet malus (2+0.02) | +12.7 Elo, H1 | |
| R9: history update on hash-table cutoffs, blended reverse futility score, PV late-move extension (2+0.02) | +7.8 Elo, LLR 2.63 at 6000 games, kept | |
| R10: reduced-move re-search depth set by the reduced score (2+0.02) | +22.0 Elo, H1 | |
| R11: Syzygy tablebases with 3-4-5 piece files (5+0.05) | +13.3 Elo, H1 | |
| R12: search the hash move before scoring the rest (2+0.02) | +7.7 Elo, H1 | about 2970 ± 29 (800 games vs SF 19 at 2600 to 3190, Syzygy on) |
| R13: NNUE eval trained on 17M self-play positions (2+0.02) | +98.8 Elo, H1 at 354 games | |
| R14: net retrained on 38M positions, half labeled by the NNUE engine itself (2+0.02) | +89.9 Elo, H1 at 308 games | |
| R15: second round of self-labeled data, 67M positions (2+0.02) | +75.3 Elo, H1 at 370 games | |
| R16: third round of self-labeled data, 92M positions (2+0.02) | +33.0 Elo, H1 at 770 games | |
| R17: train on search scores only, no game-result blend (2+0.02) | +48.4 Elo, H1 at 484 games | |

## Done

- [x] S1 time management
- [x] S2 capture history and improving flag
- [x] Pawn hash cache, bench identical
- [x] S3 correction history keyed by pawn structure
- [x] S3 razoring
- [x] S4 four-entry TT buckets with aging, real hashfull
- [x] S5 ProbCut
- [x] S6 history pruning
- [x] S7 separate malus
- [x] S8 eval: threats, hanging pieces, passer king distance, unstoppable passers, tropism, mop-up and KBNK, endgame scaling
- [x] Search constants as UCI tunables, SPSA driver, EPD input for the tuner
- [x] Testing: adjudication, configurable SPRT bounds, `results.md` logging, UCI tests, fuzz script, `make pgo`

- [x] S9 eval tuned on Zurichess quiet-labeled, 1.43M positions, now the only parameter table
- [x] Rewrote SEE (swap list, 47M-case differential test), magic init and option parsing; bench positions replaced with standard perft positions
- [x] Split into `src/` modules (bitboard, position, eval, transposition, search, main); eval moved out of `Pos`; `negamax` and the UCI loop broken into smaller functions; bench unchanged
- [x] Rewamp pass: shared `addTerm`, `push`, `halve`, `squareColor`, one castling path, perft on `legalMoves`, scripts through `common.sh`; bench unchanged
- [x] Renamed cryptic identifiers (`Pos` to `Position`, `P` to `PARAMS`, `tv` to `tuned`, short locals to whole words); bench and trace unchanged
- [x] Renamed files and the remaining short names (`tt` to `transposition`, `spsa.py` to `tune_search.py`, `tune.py` to `tune_eval.py`, `m` to `move`, `c` to `color`); bench, trace and tuner output unchanged
- [x] Descriptive file names: `board_tables`, `evaluation`, `transposition_table`, `docs/architecture.md`, and scripts named for what they do (`compare_versions.sh`, `rate_vs_stockfish.sh`, `stress_test.sh`, `test_move_generation.sh`, `test_uci.sh`, `generate_games.sh`, `common.sh`); `stress_test.sh` no longer fails when no game crashes
- [x] Published to GitHub `main`
- [x] Self-tests (`./bilota selftest`, first step of `make test`): eval colour symmetry, incremental key and eval state over 2000 random moves, SEE cases, TT round trip
- [x] `make debug` sanitizer build (address, undefined); the release workflow gates on it, `make check` and `-Werror` before building six platforms
- [x] UCI reports illegal moves, bad option values and unknown options with `info string` instead of crashing
- [x] `Node` and `TriedMoves` structs for `lmrReduction` and `onCutoff`; bench unchanged
- [x] Docs index, architecture rules in AGENTS.md, sample win against Stockfish 3190 in `docs/`
- [x] Syzygy tablebases: own WDL and DTZ prober, probes in search and a DTZ root filter, four UCI options, `tbhits`; bench unchanged without a path

## In progress

- [ ] Nothing running

## Next

- [x] Rating against limited Stockfish: about 2970 ± 29, 800 games
- [x] Rating with the NNUE: about 3085 ± 30, 600 games vs SF 19 at 2800 to 3190
- [ ] Re-run loss analysis on the new games
- [x] Measure the PGO speedup: about 2% with clang (median of 20 bench pairs, faster in 18), same node count; not worth a release build step
- [ ] Full `scripts/stress_test.sh` run (60-game run passed)

## Later, when there is machine time

- [ ] Long time control confirmation at 20+0.2
- [ ] SPSA tuning of search constants, then SPRT the result
- [ ] Per-change SPRTs for S2 to S8 to see what each one adds
- [ ] Larger tuning data (lichess-big3-resolved) and re-tune

## Backlog

Rough priority within each group, highest first. Every search or eval item needs an SPRT before it stays.

### Move ordering and history

In test order. Each is one SPRT; the first three shared one run to save machine time.

- [x] Keep 75% of history between searches instead of halving: change `halve` to `* 3 / 4`, or put the factor in `TUNE`. Confirm at 20+0.2, the gain may shrink at longer time controls
- [x] Correction history keyed by each side's non-pawn pieces and by the last two moves. Needs a `nonPawnKey[2]` updated in `make`; `corrected` sums the tables with weights. Likely worth more here, since a hand-written eval errs by piece setup
- [x] Threat bonus in `quietScore`: reward moving a piece off a square attacked by a cheaper piece, penalise moving onto one. Compute the attacked-by-pawn, by-minor and by-rook bitboards once per node and check nps
- [ ] ~~Capture history keyed also by whether the destination is attacked, captures scored as history plus 7 times victim value~~ (R2: -8.4 Elo, H0, dropped)
- [x] Eval-difference update: when the opponent's last quiet move dropped our static eval, raise its history. Uses `evalStack`, skip when either side was in check
- [ ] Continuation history at 4 and 6 plies: extend `continuationAt`, update at about half and 0.4 of the 1-ply bonus
- [ ] Pawn history `[pawnKey & 8191][piece][to]` as `int16_t` (about 12.6 MB per thread)
- [ ] Low-ply history for ply < 5, cleared each search
- [ ] History bonus and malus constants into `TUNE` for SPSA
- [ ] Counter-move table, only after the rest; 1-ply continuation history already covers most of it

### Search

- [ ] Double and negative singular extensions (extend twice when far below the singular beta, reduce the TT move when the multicut fails)
- [ ] LMR tweaks: reduce more on cut nodes, less for moves that give check or escape a threat, reduce captures with bad capture history
- [ ] Null move verification search at high depth, to guard zugzwang endgames
- [ ] Futility and SEE margins scaled by history, quiet move futility in qsearch
- [ ] Internal iterative reduction on PV nodes as well as cut nodes
- [ ] Check extension limits and recapture extension test
- [ ] Mate distance pruning in qsearch, TT cutoffs on PV nodes at higher depth

### Time management

- [ ] Tune the stability, score-drop and node-share factors with SPSA
- [x] Move at once when there is only one legal move
- [ ] Spend less when one move is clearly best
- [ ] Use the increment better in sudden death and handle `movestogo` with tests
- [x] Pondering (`go ponder`, `ponderhit`, `bestmove ... ponder`)

### Evaluation

- [x] NNUE: 768 inputs, 256 hidden per side, 8 output buckets, trained on Bilota's own self-play (+99 Elo over the hand-written eval, +90, +75 and +33 more after three rounds of self-labeled data)
- [ ] Next nets: more data, labels from the NNUE engine itself, a wider hidden layer
- [ ] Knight outposts, bishop long diagonals, bad bishop behind own pawns
- [ ] Rook on seventh, connected rooks, queen and rook battery
- [ ] Pawn storms against the enemy king, king safety by safe checks
- [ ] Space term for closed middlegames
- [ ] Candidate and connected passed pawns, backward pawns, pawn islands
- [ ] More endgame knowledge: KPK bitbase, rook endgame scale (wrong rook pawn, Philidor), KQKP
- [ ] Model the endgame scale in the tuner instead of ignoring it

### Endgame tablebases

- [x] Syzygy probing: own prober, WDL in search, DTZ at root, `SyzygyPath` and related options

### UCI and features

- [x] MultiPV
- [ ] Chess960 (castling as king takes rook, `UCI_Chess960`)
- [x] `UCI_LimitStrength` and `UCI_Elo` for weaker play, recalibrated for the NNUE (within the error bars of Stockfish at the same setting at 1600, 2400 and 2800, 120 games each)
- [x] `go nodes`, `go mate`, `searchmoves`
- [x] Clear Hash button, `bench` with depth argument

### Speed

- [ ] Legal move generation with pin masks instead of make-then-test
- [ ] Staged move generation (TT move, captures, killers, quiets) so cutoffs skip generating quiets
- [ ] Incremental attack maps or lazy eval for qsearch
- [ ] Prefetch the TT bucket on make
- [ ] Large pages for the TT, NUMA-aware threads
- [ ] Measure Lazy SMP scaling at 2, 4, 8 threads and fix whatever stops it scaling

### Testing and infrastructure

- [ ] Self-hosted test queue (a script) so several changes run unattended
- [ ] Non-regression SPRT bounds [-3, 1] for simplifications
- [ ] Regular rating against a fixed engine pool, not only Stockfish limited
- [ ] Track bench and nps per commit in `results.md`
- [x] Built-in board: `./bilota play` serves a local page to play the engine at a chosen rating
- [x] Data generation pipeline: self-play with search-score labels (`./bilota datagen`)
- [x] Sanitizer and debug builds (`make debug`)
- [x] Continuous integration on release: `make check`, sanitizers, `-Werror` build and `make test` on six platforms
- [x] Run the same checks on every push to `main` (docs-only pushes skipped)

### Code health

- [ ] Reduce `Searcher` size so each thread allocates less
- [x] Unit tests for SEE and TT packing (self-tests); repetition and fifty-move covered by the UCI tests

### Release

- [ ] Version number and changelog
- [x] Release builds: Linux x86-64-v3, x86-64-v2 and arm64, macOS arm64, Windows x86-64-v3 and v2
- [ ] Submit to CCRL or a public rating list

