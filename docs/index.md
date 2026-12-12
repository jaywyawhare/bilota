# Bilota docs

Bilota is a UCI chess engine: it searches with principal variation search over bitboards and scores positions with an NNUE trained on its own self-play. These pages cover how it works, how changes are proven, and how its numbers are fitted.

| Page | Covers |
|---|---|
| [Architecture](architecture.md) | The source files, the board, the search and the evaluation. |
| [NNUE](nnue.md) | The network, self-play data, training and the Elo of each round. |
| [Testing](testing.md) | Correctness checks, sanitizers, bench, SPRT matches and rating against Stockfish. |
| [Tuning](tuning.md) | Fitting the eval with the Texel tuner and the search constants with SPSA. |
| [Contributing](https://github.com/jaywyawhare/bilota/blob/main/CONTRIBUTING.md) | The issue and pull request flow, and what a change must prove. |
| [Code rules](https://github.com/jaywyawhare/bilota/blob/main/AGENTS.md) | Commands, conventions and the rules every change follows. |

Not built yet: an opening book, Chess960 and pondering. The [roadmap](https://github.com/jaywyawhare/bilota/blob/main/roadmap.md) lists what is planned.
