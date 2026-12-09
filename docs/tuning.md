# Tuning

## Eval (Texel)

Fits the `PARAMS` weights so that `sigmoid(eval)` predicts game results.

```sh
python3 scripts/tune_eval.py --freeze pst,danger tools/data/quiet-labeled.v7.epd out.txt
```

- Input is PGN games or labeled EPD. Only quiet positions are used: not in check, and no winning capture.
- 10% of the games are held out. The run tries three L2 strengths and keeps the one with the lowest holdout error.
- `--freeze` keeps parameter groups fixed. Groups: `pst`, `mobility0` to `mobility5`, `danger`, `passed`, `scalar`.
- Mobility tables are re-centered after the fit, so piece values do not drift.
- The output is a `const Score PARAMS[PARAM_COUNT]` literal. Paste it over the one in `src/evaluation.cpp`, then run an SPRT.

Needs Python with `chess`, `numpy` and `scipy`.

Data: Zurichess `quiet-labeled.v7.epd` (1.43M positions), or self-play from `./scripts/generate_games.sh`. More data tunes better. A full tune on a few thousand self-play games overfit and lost 192 Elo.

## Search (SPSA)

```sh
python3 scripts/tune_search.py 1000 5+0.05
```

- Tunes every constant in the `TUNE` table through its UCI option.
- Each iteration plays a pair of slightly shifted settings against each other, then moves each constant toward the side that scored better.
- State is saved to `spsa_state.json` after every iteration, so a stopped run resumes.
- When it finishes, copy the values into `TUNE` and run an SPRT.

Each iteration plays one game pair per spare core, so 1000 iterations at 5+0.05 take several hours.

## Adding a term

- Eval: add a `P_*` index, give it a starting value in `PARAMS`, and add it with `addTerm` (the `add` lambda in `evaluate`). The tuner picks it up automatically.
- Search: add a `T_*` entry to `TUNE` and read it with `tuned(T_*)`. SPSA picks it up automatically.
