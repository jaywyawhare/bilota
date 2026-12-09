# Bilota

A UCI chess engine in C++20. Bitboards, alpha-beta search, a hand-written eval tuned on real games, and Lazy SMP threads. No dependencies beyond the standard library.

## Build

```sh
make          # ./bilota
make pgo      # profile-guided build, faster, same search
make test     # perft and UCI checks
```

Needs clang++ or g++ (set `CXX`) on Linux or macOS, x86-64 or ARM. Builds for the CPU it runs on (`-march=native`, or `-mcpu=native` on ARM). `make pgo` needs clang and `llvm-profdata`.

## Use

Load `./bilota` in any UCI GUI (Cute Chess, Arena, Banksia) or talk to it directly:

```
position startpos moves e2e4
go wtime 60000 btime 60000 winc 1000 binc 1000
```

Extra commands: `go perft <depth>`, `eval`, `bench`.

| Option | Default | |
|---|---|---|
| Hash | 64 | transposition table size in MiB |
| Threads | 1 | search threads |
| Move Overhead | 50 | ms kept back per move for GUI and network lag |

The engine also lists about 20 search constants (`Razor`, `RfpMargin`, ...). They exist for tuning; leave them at their defaults for play.

## Command line

| Command | Does |
|---|---|
| `./bilota bench` | fixed search on 6 positions, prints nodes and speed |
| `./bilota params` | prints the eval parameters |
| `./bilota trace` | reads `fen|result` lines, prints eval features for the tuner |

## Strength

Every search or eval change is kept only after it wins an SPRT match against the previous version. The log is in [results.md](results.md) and the plan is in [roadmap.md](roadmap.md). The last rating against limited Stockfish was about 2700 at 10+0.1. Since then, later versions have gained about 190 Elo in self-play; the rating has not been re-measured yet.

## Docs

- [docs/architecture.md](docs/architecture.md): how the engine works
- [docs/testing.md](docs/testing.md): correctness checks, SPRT, rating
- [docs/tuning.md](docs/tuning.md): eval and search tuning
- [AGENTS.md](AGENTS.md): rules for contributors and coding agents

## Layout

```
src/            the engine (see docs/architecture.md)
scripts/        testing and tuning tools
tools/          fastchess, opening book, data (not committed)
results.md      every match result
roadmap.md      done, in progress, next
```

## Credits

Starting piece-square tables from PeSTO by Ronald Friederich. Eval tuned on the Zurichess quiet-labeled positions. Matches run with fastchess. Perft and bench positions from the Chess Programming Wiki.

## License

Non-commercial, see [LICENSE.md](LICENSE.md).
