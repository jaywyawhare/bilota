# Bilota docs

Bilota is a UCI chess engine: it searches with principal variation search over bitboards and scores positions with a hand-written, tuned evaluation. These pages cover how it works, how changes are proven, and how its numbers are fitted.

| Page | Covers |
|---|---|
| [Architecture](architecture.md) | The source files, the board, the search and the evaluation. |
| [Testing](testing.md) | Correctness checks, sanitizers, bench, SPRT matches and rating against Stockfish. |
| [Tuning](tuning.md) | Fitting the eval with the Texel tuner and the search constants with SPSA. |
| [Contributing](../CONTRIBUTING.md) | The issue and pull request flow, and what a change must prove. |
| [Code rules](../AGENTS.md) | Commands, conventions and the rules every change follows. |

Not built yet: a neural network eval (NNUE), endgame tablebases, an opening book, Chess960 and pondering. The [roadmap](../roadmap.md) lists what is planned.
