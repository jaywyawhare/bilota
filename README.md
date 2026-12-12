<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/brand/bilota-banner-dark.png">
    <img alt="Bilota, a UCI chess engine in C++20" src="assets/brand/bilota-banner-light.png" width="100%">
  </picture>
</p>

<p align="center">
  <b>A ~3085 Elo UCI chess engine in C++20, with an NNUE trained on its own games and no dependencies.</b><br/>
  Bitboards, principal variation search, an eval tuned on 1.4M positions, and multithreaded search.
</p>

<p align="center">
  <a href="https://github.com/jaywyawhare/bilota/actions/workflows/release.yml"><img src="https://github.com/jaywyawhare/bilota/actions/workflows/release.yml/badge.svg" alt="Release build" /></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/license-DBaJ--NC--CFL-blue" alt="License" /></a>
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus" alt="C++20" />
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey" alt="Platforms" />
  <img src="https://img.shields.io/badge/Elo-~3085-success" alt="Elo ~3085" />
</p>

## Why Bilota

- **A small NNUE trained only on its own games.** Labels come from Bilota's own searches, and the trainer ships in `scripts/`. The readable hand-written eval stays for tuning and tracing.
- **Every change is proven.** A search or eval change is kept only after it wins an SPRT match; the full log is in [results.md](results.md).
- **No dependencies.** C++20 and the standard library, nothing else.
- **Runs everywhere.** Prebuilt binaries for Linux, macOS and Windows, and builds with clang or gcc on x86-64 and ARM.
- **Built to be tuned.** A Texel tuner for the eval and an SPSA tuner for the search ship with it.
- **Small enough to read.** About 1,600 lines of engine code in six modules, plus self-tests.

## Strength

600 games at 10+0.1 against Stockfish 19 limited with `UCI_Elo`, 200 games per level, with the 3-4-5 piece Syzygy tables loaded:

| Opponent | Bilota score | Draws | Implied Elo |
|---|---|---|---|
| Stockfish 2800 | 77.5% | 24% | 3015 |
| Stockfish 3000 | 63.0% | 34% | 3092 |
| Stockfish 3190 | 44.2% | 43% | 3150 |
| **Overall** | 61.6% | 34% | **3085 ± 30** |

A [sample win](docs/sample-game.pgn) as White against Stockfish 3190, ending in mate on move 57.

## Get it

Each [release](https://github.com/jaywyawhare/bilota/releases) has prebuilt binaries for Linux, macOS (Apple silicon) and Windows. On x86-64, take `x86-64-v3` for CPUs with AVX2 (Intel from 2013, AMD Zen) and `x86-64-v2` for older ones.

To build from source:

```sh
git clone https://github.com/jaywyawhare/bilota.git
cd bilota
make
./bilota bench
```

Needs clang++ or g++ (set `CXX`) on Linux, macOS, or Windows under MSYS2, x86-64 or ARM. Builds for the CPU it runs on (`-march=native`, or `-mcpu=native` on ARM). `make pgo` needs clang and `llvm-profdata`.

## Play against it

The quickest way is the built-in board. Run `./bilota play` and open `localhost:8080`. Pick your color, the engine rating (1320 to 2900, or full strength) and the time per move. The page shows the engine's depth, eval and nodes after each move, and can take back moves and copy the game as PGN. It is served from the binary and only listens on this machine; `./bilota play 9000` picks another port.

Or load it in any UCI chess GUI:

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

Extra commands: `go perft <depth>`, `eval`, `bench`, and `state`, which prints the board, the legal moves and whether the game is over.

### Over the network

`./bilota listen 4000` serves UCI on TCP port 4000, one client at a time; when a client quits or drops, it waits for the next. On the other machine, use a command that connects to it as the engine, for example `nc <host> 4000`, and the GUI or match runner drives Bilota as if it were local. Anyone who can reach the port controls the engine, so open it only to trusted networks or reach it through an SSH tunnel.

| Option | Default | |
|---|---|---|
| Hash | 64 | transposition table size in MiB |
| Threads | 1 | search threads |
| Ponder | false | lets a GUI ponder: `go ponder` searches on the opponent's time until `ponderhit` or `stop` |
| MultiPV | 1 | best lines to report, each with `multipv N` |
| UCI_LimitStrength | false | play weaker, at about `UCI_Elo` |
| UCI_Elo | 1500 | target strength from 1320 to 2900, calibrated against Stockfish limited to the same Elo |
| Move Overhead | 50 | ms kept back per move for GUI and network lag |
| SyzygyPath | `<empty>` | folders holding Syzygy `.rtbw` and `.rtbz` files, joined by `:` (or `;`) |
| SyzygyProbeDepth | 1 | least remaining depth at which search probes the tables |
| Syzygy50MoveRule | true | treat wins and losses the fifty-move rule spoils as draws |
| SyzygyProbeLimit | 7 | most pieces a position may have to be probed; 0 turns probing off |

With `SyzygyPath` set, Bilota keeps only the root moves that hold the tablebase result and reports `tbhits`. When winning it searches every move that still wins with a ply to spare under the fifty-move rule, plays a mate when the search finds one, and otherwise plays the fastest conversion. Without DTZ (`.rtbz`) files it still filters root moves by WDL.

The engine also lists about 20 search constants (`Razor`, `RfpMargin`, ...). They exist for tuning; leave them at their defaults for play.

## Docs

Start at [docs/index.md](docs/index.md).

- [docs/architecture.md](docs/architecture.md): how the engine works
- [docs/testing.md](docs/testing.md): correctness checks, SPRT, rating
- [docs/tuning.md](docs/tuning.md): eval and search tuning
- [AGENTS.md](AGENTS.md): code rules for contributors and coding agents

## Development

To contribute, read [CONTRIBUTING.md](CONTRIBUTING.md).

```sh
make          # ./bilota
make pgo      # profile-guided build, faster, same search
make test     # perft, UCI checks and self-tests
make debug    # same tests and bench under address and undefined-behavior sanitizers
```

| Command | Does |
|---|---|
| `./bilota bench` | fixed search on 6 positions, prints nodes and speed |
| `./bilota params` | prints the eval parameters |
| `./bilota trace` | reads `fen|result` lines, prints eval features for the tuner |

### How changes are tested

Every search or eval change is kept only after it wins an SPRT match against the previous version. The match log is in [results.md](results.md) and the plan is in [roadmap.md](roadmap.md).

Match and rating scripts need a `tools/` folder, which is not committed:

- `tools/fastchess/fastchess`: build from [fastchess](https://github.com/Disservin/fastchess)
- `tools/books/8moves_v3.pgn`: unzip from the [Stockfish books](https://github.com/official-stockfish/books/blob/master/8moves_v3.pgn.zip)
- `tools/data/quiet-labeled.v7.epd`: Zurichess quiet-labeled positions, only for eval tuning
- `stockfish` on your `PATH`, only for rating

## Credits

Starting piece-square tables from PeSTO by Ronald Friederich. Eval tuned on the Zurichess quiet-labeled positions. Matches run with fastchess. Perft and bench positions from the Chess Programming Wiki.

## License

Non-commercial, see [LICENSE.md](LICENSE.md).
