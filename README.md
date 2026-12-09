# Bilota

[![Release build](https://github.com/jaywyawhare/bilota/actions/workflows/release.yml/badge.svg)](https://github.com/jaywyawhare/bilota/actions/workflows/release.yml)
[![License](https://img.shields.io/badge/license-DBaJ--NC--CFL-blue)](LICENSE.md)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus)
![Platforms](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey)
![Elo](https://img.shields.io/badge/Elo-~2900-success)

A UCI chess engine in C++20: bitboards, principal variation search, a hand-written evaluation tuned on 1.4M positions, and multithreaded search. No dependencies beyond the standard library.

**Strength:** about 2900 Elo (2920 ± 34) against Stockfish 19 limited to 2600 to 3190 Elo, 400 games at 10+0.1.

## Quick start

Each [release](https://github.com/jaywyawhare/bilota/releases) has prebuilt binaries for Linux, macOS (Apple silicon) and Windows. On x86-64, take `x86-64-v3` for CPUs with AVX2 (Intel from 2013, AMD Zen) and `x86-64-v2` for older ones.

To build from source:

```sh
git clone https://github.com/jaywyawhare/bilota.git
cd bilota
make
./bilota bench
```

Needs clang++ or g++ (set `CXX`) on Linux, macOS, or Windows under MSYS2, x86-64 or ARM. Builds for the CPU it runs on (`-march=native`, or `-mcpu=native` on ARM). `make pgo` needs clang and `llvm-profdata`.

```sh
make          # ./bilota
make pgo      # profile-guided build, faster, same search
make test     # perft and UCI checks
```

## Play against it

Bilota has no board of its own. Load it in any UCI chess GUI:

1. Install a GUI: [Cute Chess](https://github.com/cutechess/cutechess), [Arena](http://www.playwitharena.de) or [Banksia](https://banksiagui.com).
2. Add a new engine, choose UCI, and point it at the `bilota` binary.
3. Set `Hash` and `Threads` to taste and start a game.

Or talk to it directly:

```
$ ./bilota
position startpos
go depth 14
info depth 14 score cp 31 nodes 245105 nps 811605 time 302 hashfull 8 pv e2e4 c7c5 g1f3 b8c6 f1d3 d7d6 b1c3 e7e6 e1g1 g8f6 f1e1 c6d4 f3d4 c5d4
bestmove e2e4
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

## How it is tested

Every search or eval change is kept only after it wins an SPRT match against the previous version. The match log is in [results.md](results.md) and the plan is in [roadmap.md](roadmap.md).

Match and rating scripts need a `tools/` folder, which is not committed:

- `tools/fastchess/fastchess`: build from [fastchess](https://github.com/Disservin/fastchess)
- `tools/books/8moves_v3.pgn`: unzip from the [Stockfish books](https://github.com/official-stockfish/books/blob/master/8moves_v3.pgn.zip)
- `tools/data/quiet-labeled.v7.epd`: Zurichess quiet-labeled positions, only for eval tuning
- `stockfish` on your `PATH`, only for rating

## Docs

- [docs/architecture.md](docs/architecture.md): how the engine works
- [docs/testing.md](docs/testing.md): correctness checks, SPRT, rating
- [docs/tuning.md](docs/tuning.md): eval and search tuning
- [AGENTS.md](AGENTS.md): code rules for contributors and coding agents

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
