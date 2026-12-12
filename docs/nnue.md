# NNUE

Bilota scores positions with a small neural network trained only on its own self-play. The hand-written eval stays in `src/evaluation.cpp` for `trace`, `params` and the Texel tuner.

## Network

| Part | Shape |
|---|---|
| Inputs | 768 per side: 12 piece types x 64 squares, black seen mirrored |
| Hidden | 256 per side, SCReLU |
| Output | 8 buckets picked by piece count, `(pieces - 2) / 4` |
| Quantization | feature weights x255, output weights x64, int16 accumulator |

The accumulator lives in `Position` and is copied with it. `addPiece` and `removePiece` queue feature changes, and `make` applies them in one pass. `nets/bilota.nnue` is embedded into the binary at build time, so `NNUE_HIDDEN` and `NNUE_BUCKETS` in `src/nnue.h` must match the net.

`./bilota selftest` rebuilds the accumulator from scratch after every move and checks it against the incremental one.

## Data

```sh
./bilota datagen <games> <seed> <file> [nodes]
```

Each game starts with 8 or 9 random plies and is dropped if the score is above 300 cp after them. Moves are searched at a fixed node count (8000 by default). Games are adjudicated as wins at 2000 cp for 4 plies and as draws at 10 cp for 10 plies after ply 80.

Only quiet positions are kept: not in check, best move not a capture or promotion, no mate score. Each is a 28-byte record: occupancy, packed piece nibbles, white-relative score, result (0, 1, 2 for white) and side to move.

## Training

```sh
python3 scripts/train_nnue.py <out.nnue> <data dir> [hidden] [epochs] [lambda]
```

The loss is MSE between `sigmoid(out)` and `lambda * sigmoid(score / 400) + (1 - lambda) * result`. It runs on MPS, CUDA or CPU and needs `torch` and `numpy`. Copy the output to `nets/bilota.nnue` and rebuild.

## Rounds

Each net generated the data for the next one. Every row is an SPRT at 2+0.02 against the build before it.

| Net | Data | Elo |
|---|---|---|
| v2 | 17M positions from the hand-written eval | +98.8 |
| v3 | 38M, half labeled by v2 | +89.9 |
| v4 | 67M | +75.3 |
| v5 | 92M | +33.0 |
| v5s | same data, lambda 1.0 | +48.4 |

Tried and dropped:

| Change | Elo |
|---|---|
| 512 hidden | -38, -80 |
| 24 epochs instead of 12 | +1 |
| self-labeled data only, no hand-written eval data | -36 |
| lambda 0.5, more weight on game results | -140 |
| varied openings: noisy pick among the top moves for the first 15 moves | -4 |

Against Stockfish 19 limited with `UCI_Elo` the NNUE build rates about 3085 ± 30, up from 2970 with the hand-written eval. See [Testing](testing.md#rating).
