# Contributing

Bilota takes small, measured changes.

## The flow

```
open an issue  ->  agree on it  ->  open a PR with proof  ->  review and merge
   (anyone)        (maintainer)            (you)
```

- **Search or eval change:** open an issue first. Proving one takes hours of games, so agree on the idea before you spend them.
- **Bug fix, docs, build or test change:** open the PR directly.

Link the issue in the PR with `Closes #N` and fill in the [PR template](.github/pull_request_template.md).

## What a change needs

- **Refactor or speedup:** the `./bilota bench` node count must not change. State it before and after.
- **Search or eval change:** it must win an SPRT match against `main`. Run `./scripts/compare_versions.sh main` and paste the final Elo, game count and verdict into the PR. Setup of the `tools/` folder is in the [README](README.md#how-it-is-tested).
- **Bug fix:** a failing case (FEN and commands) that the fix makes pass.
- **Breaking change:** a UCI option renamed or removed, or a changed command or output format. Describe it in the PR.

Every PR passes `make test` and `make check`, and holds one change. Changes judged from a few games or one position are not accepted.

## Code rules

The full rules are in [AGENTS.md](AGENTS.md). The short version:

- Match the surrounding code and reuse existing helpers before adding new ones.
- Whole-word names, `camelCase` for functions and variables, `UPPER_CASE` for constants and tables.
- Search constants go in the `TUNE` table, eval weights in `PARAMS`, so the tuners can see them.
- No dependencies beyond the C++ standard library.
- One-line commit messages that say what changed.

## Reporting bugs

Open an issue with the position (FEN), the commands you sent, what the engine did, and what you expected.
