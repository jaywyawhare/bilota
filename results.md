# Results

Every SPRT run appends a row here (`scripts/compare_versions.sh`). The rows below come from the development history, so their Commit and Base columns name the stage from `roadmap.md` instead of a commit hash.

| Date | Commit | Change | Base | TC | Bounds | Elo | Games | Result |
|---|---|---|---|---|---|---|---|---|
| 2026-12-09 | A | SEE ordering and pruning, qsearch evasions, safer time management | v0 | 5+0.05 | [0, 5] | 45.70 +/- 13.80 | 1124 | H1 was accepted |
| 2026-12-09 | B | Mobility, king attack and shelter, pawn structure, rook files | A | 5+0.05 | [0, 5] | 89.00 +/- 21.67 | 722 | H1 was accepted |
| 2026-12-09 | C | Continuation history, singular extensions, TT static eval | B | 5+0.05 | [0, 5] | 22.82 +/- 9.32 | 2104 | H1 was accepted |
| 2026-12-09 | D | Texel-tuned eval, all parameters | C | 5+0.05 | [0, 5] | -191.93 +/- 33.33 | 430 | H0 was accepted |
| 2026-12-09 | E | Texel-tuned non-PST terms, anchored mobility | C | 5+0.05 | [0, 5] | | 30 | stopped |
| 2026-12-09 | S1 | Scale soft time limit by best-move stability, score drop and node share | C | 5+0.05 | [0, 5] | 24.57 +/- 9.39 | 1870 | H1 was accepted |
| 2026-12-09 | S2 to S8 | Steps 2-8 combined: capture history, improving, correction history, razoring, TT buckets, ProbCut, history pruning, malus, eval terms | S1 | 2+0.02 | [0, 10] | 128.23 +/- 28.06 | 252 | H1 was accepted |
| 2026-12-09 | S9 | Use eval parameters Texel-tuned on Zurichess quiet-labeled | S2 to S8 | 2+0.02 | [0, 10] | 39.03 +/- 18.38 | 742 | H1 was accepted |
| 2026-12-09 | R1 | Non-pawn and move correction history, threat-aware quiet ordering, keep 3/4 of history | S9 | 2+0.02 | [0, 5] | 26.93 +/- 10.18 | 1784 | H1 was accepted |
| 2026-12-09 | R2 | Capture history keyed by defended destination, captures ordered by victim value plus history | R1 | 2+0.02 | [0, 5] | -8.39 +/- 6.23 | 4390 | H0 was accepted |
| 2026-12-09 | R3 | Raise history of the opponent's quiet move when it dropped our eval | R1 | 2+0.02 | [0, 5] | 14.63 +/- 7.36 | 3516 | H1 was accepted |
| 2026-12-09 | R4 | Continuation history at four and six plies | R3 | 2+0.02 | [0, 5] | 2.10 +/- 4.20 | 10400 | stopped, no clear gain |
| 2026-12-09 | R5 | Pawn and low-ply history | R3 | 2+0.02 | [0, 5] | 0.92 +/- 5.33 | 6010 | stopped, no clear gain |
| 2026-12-09 | R6 | Store qsearch results in the hash table | R3 | 2+0.02 | [0, 5] | 13.33 +/- 6.74 | 3572 | H1 was accepted |
| 2026-12-09 | R7 | Add correction history for minor and major piece placement | R3 | 2+0.02 | [0, 5] | 13.65 +/- 6.92 | 3616 | H1 was accepted |
