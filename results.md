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
| 2026-12-09 | contgrav | Damp continuation history by the sum of its entries | R3 | 2+0.02 | [0, 5] | -3.04 +/- 8.11 | 2512 | stopped, no gain |
| 2026-12-09 | alpharaise | Search the remaining moves shallower after alpha is raised | R3 | 2+0.02 | [0, 5] | 6.46 +/- 5.86 | 5004 | stopped, likely positive |
| 2026-12-09 | capsplit | Let capture history shift the good capture threshold | R3 | 2+0.02 | [0, 5] | -3.61 +/- 7.96 | 2500 | stopped, no gain |
| 2026-12-09 | threatrfp | Drop the improving credit in reverse futility when a piece hangs | R3 | 2+0.02 | [0, 5] | 1.47 +/- 8.36 | 2598 | stopped, no clear gain |
| 2026-12-09 | qsfut | Prune captures in qsearch that cannot lift the score past alpha | R3 | 2+0.02 | [0, 5] | 1.78 +/- 6.27 | 4298 | stopped, no clear gain |
| 2026-12-09 | qscap | Search at most two captures per qsearch node | R3 | 2+0.02 | [0, 5] | 1.57 +/- 7.45 | 3098 | stopped, no clear gain |
| 2026-12-09 | cutcount | Reduce more when many children already failed high | R3 | 2+0.02 | [0, 5] | 4.77 +/- 5.78 | 5098 | stopped, likely positive |
| 2026-12-09 | lmrttcap | Reduce more when the hash move is a capture | R3 | 2+0.02 | [0, 5] | 4.10 +/- 5.79 | 5000 | stopped, likely positive |
| 2026-12-09 | malusdecay | Shrink the quiet malus for moves tried later | R3 | 2+0.02 | [0, 5] | 4.86 +/- 5.80 | 5002 | stopped, likely positive |
| 2026-12-09 | R8 | alpharaise, cutcount, lmrttcap, malusdecay together | R7 | 2+0.02 | [0, 5] | 12.66 +/- 6.59 | 3872 | H1 was accepted |
| 2026-12-09 | ttcut | Update history on a quiet hash-table cutoff | R3 | 2+0.02 | [0, 5] | 11.31 +/- 6.16 | 4362 | H1 was accepted |
| 2026-12-09 | ttcut | Update history on a quiet hash-table cutoff | R8 | 2+0.02 | [0, 5] | 5.49 +/- 5.69 | 5004 | stopped, likely positive |
| 2026-12-09 | ttprune | Use the hash-table score as the pruning eval when its bound agrees | R8 | 2+0.02 | [0, 5] | -2.64 +/- 7.98 | 2500 | stopped, no gain |
| 2026-12-09 | aspfh | Search shallower after an aspiration fail-high | R8 | 2+0.02 | [0, 5] | 0.56 +/- 8.16 | 2500 | stopped, no gain |
| 2026-12-09 | rfpblend | Return a blend of eval and beta from reverse futility | R8 | 2+0.02 | [0, 5] | 5.31 +/- 5.67 | 5100 | stopped, likely positive |
| 2026-12-09 | nmpnear | Search shallower when the null move nearly fails high | R8 | 2+0.02 | [0, 5] | -13.74 +/- 8.17 | 2504 | stopped, worse |
| 2026-12-10 | pvlmrneg | Let late moves at PV nodes extend by one ply | R8 | 2+0.02 | [0, 5] | 3.47 +/- 5.60 | 5012 | stopped, likely positive |
| 2026-12-10 | lmphist | Scale the late move count by quiet history | R8 | 2+0.02 | [0, 5] | -3.75 +/- 8.03 | 2502 | stopped, no gain |
| 2026-12-10 | corrplex | Reduce less when the eval correction is large | R8 | 2+0.02 | [0, 5] | 1.68 +/- 7.25 | 3100 | stopped, no clear gain |
| 2026-12-10 | caplmr | Reduce losing captures late in the move list | R8 | 2+0.02 | [0, 5] | 2.15 +/- 5.70 | 5012 | stopped, no clear gain |
| 2026-12-10 | qsblend | Blend fail-high scores toward beta in qsearch | R8 | 2+0.02 | [0, 5] | -1.47 +/- 7.86 | 2600 | stopped, no gain |
| 2026-12-10 | R9 | ttcut, rfpblend, pvlmrneg together | R8 | 2+0.02 | [0, 5] | 7.76 +/- 5.22 | 6002 | stopped at LLR 2.63 of 2.94, interval above zero, kept |
| 2026-12-10 | lmrdeep | Re-search reduced moves deeper or shallower by their reduced score | R8 | 2+0.02 | [0, 5] | 10.59 +/- 5.94 | 4726 | H1 was accepted |
| 2026-12-10 | R10 | Re-search reduced moves deeper or shallower by their reduced score | R9 | 2+0.02 | [0, 5] | 21.99 +/- 8.81 | 1978 | H1 was accepted |
| 2026-12-10 | failow | Reward the opponent quiet move when this node fails low | R9 | 2+0.02 | [0, 5] | 6.67 +/- 5.76 | 5000 | stopped, likely positive |
| 2026-12-10 | histfut | Skip futility pruning for quiets with strong history | R9 | 2+0.02 | [0, 5] | -4.28 +/- 7.72 | 2600 | stopped, no gain |
| 2026-12-10 | cutdepth | Give a larger history bonus when a cutoff beats beta by a wide margin | R9 | 2+0.02 | [0, 5] | 3.00 +/- 5.86 | 5102 | stopped, no clear gain |
| 2026-12-10 | rule50 | Damp the eval as the fifty-move counter grows | R9 | 2+0.02 | [0, 5] | 0.83 +/- 8.21 | 2504 | stopped, no gain |
| 2026-12-10 | egscale | Apply the endgame scale to the endgame score only | R9 | 2+0.02 | [0, 5] | 1.11 +/- 7.14 | 2502 | stopped, no gain |
| 2026-12-10 | lmrcont | Update continuation history after a reduced move re-search | R9 | 2+0.02 | [0, 5] | 3.75 +/- 5.59 | 5008 | stopped, no clear gain |
| 2026-12-10 | failow | Reward the opponent quiet move when this node fails low | R10 | 2+0.02 | [0, 5] | 1.67 +/- 7.96 | 2504 | stopped, no gain |
| 2026-12-10 | R11 | Syzygy tablebases, 3-4-5 piece files loaded | R10 | 5+0.05 | [0, 5] | 13.25 +/- 6.16 | 2938 | H1 was accepted |
| 2026-12-10 | R12 | Search the hash move before scoring the rest | R11 | 2+0.02 | [0, 5] | 7.68 +/- 4.87 | 6698 | H1 was accepted |
