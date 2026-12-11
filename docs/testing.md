# Testing

## Correctness

```sh
make test               # perft on 5 positions, UCI checks, then self-tests
make debug              # make test and bench under ASan and UBSan
./scripts/stress_test.sh       # 400 fast games, one side on 2 threads
```

The UCI checks cover the handshake, options, mate in one, stalemate, the fifty-move rule, perpetual check, an instant reply when only one move is legal, MultiPV line counts, the node cap under `UCI_LimitStrength`, the ponder move after `bestmove`, a ponder search that waits for `ponderhit`, and a UCI session over TCP with `bilota listen`. The self-tests (`./bilota selftest`) check that mirrored positions evaluate the same, that the incremental hash, piece-square sums and phase match a full recount over 2000 random moves, a table of static exchange results, and a transposition table round trip. The stress test fails on any crash, disconnect or illegal move.

With tablebase files, `BILOTA_SYZYGY=/path/to/syzygy make test` (or `make debug`) adds tablebase checks: known positions (KQvK, KRvKR, KBNvK, KPvK wins and draws, a KRPvKR win, an en passant win, a cursed win and a blessed loss), 30000 random positions whose WDL and DTZ must match one ply of play over their children (5000 more each from the 6-piece KBBBPvK and KBNvKNN tables when present), 100 won positions played to mate within the fifty-move rule with the winner always taking the slowest move the root probe keeps, and six won endgames the engine must mate at 30 ms a move. `./bilota selftest <path>` runs the same checks, skipping known positions with more pieces than the loaded tables. CI runs them on every platform with the 3 and 4 piece files.

## Bench

`./bilota bench` searches 6 fixed positions to depth 13; `./bilota bench 8` gives a quick smoke run. A refactor or speedup must leave the node count unchanged. The current count is 382712.

## Strength

Matches need `tools/fastchess/fastchess` and `tools/books/8moves_v3.pgn`.

```sh
./scripts/compare_versions.sh                    # working tree vs the baseline tag
TC=20+0.2 ./scripts/compare_versions.sh          # long time control
ELO0=0 ELO1=10 TC=2+0.02 ./scripts/compare_versions.sh   # quick screen
```

The match runs until the SPRT accepts H1 (better) or H0 (not better). It writes `sprt-<commit>.log` and adds a row to `results.md`. Draws and lost positions are adjudicated to save time.

When H1 is accepted, commit the change and run `git tag -f baseline`. When H0 is accepted, revert the change.

## Rating

```sh
./scripts/rate_vs_stockfish.sh                    # gauntlet vs Stockfish at 2000, 2400, 2800
ROUNDS=200 ./scripts/rate_vs_stockfish.sh         # tighter error bars
ENGINE=./other ./scripts/rate_vs_stockfish.sh     # rate another binary
```

Stockfish runs with `UCI_LimitStrength`, so these are ratings on its Elo scale, not on CCRL.

## Rules

- No strength claim from a few games or one position.
- Changes go in one at a time. If a combined match fails, split it and test the parts.
- Quick time controls are a screen. Confirm big changes at 20+0.2.
