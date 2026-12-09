import subprocess
import sys

import chess.pgn
import numpy as np
from scipy import sparse

ENGINE = "./bilota"
RESULT = {"1-0": 1.0, "0-1": 0.0, "1/2-1/2": 0.5}


def pgn_to_games(path):
    """
    Converts every non-book position of every finished game into "fen|result", grouped by game.
    @param path (str) PGN file
    @return (list[list[str]]) per-game lines for the engine's trace mode
    """
    games = []
    with open(path) as f:
        while game := chess.pgn.read_game(f):
            result = RESULT.get(game.headers.get("Result"))
            if result is None:
                continue
            board = game.board()
            lines = []
            for node in game.mainline():
                board.push(node.move)
                if "book" not in " ".join(node.comments):
                    lines.append(f"{board.fen()}|{result}")
            games.append(lines)
    return games


def epd_to_games(path):
    """
    Converts labeled EPD lines (fields, then a quoted result) into "fen|result", one position per group.
    @param path (str) EPD file such as Zurichess quiet-labeled
    @return (list[list[str]]) single-line groups for the engine's trace mode
    """
    games = []
    with open(path) as f:
        for line in f:
            fields = line.split()
            result = RESULT.get(line.split('"')[1]) if '"' in line else None
            if result is not None and len(fields) >= 4:
                games.append([f"{' '.join(fields[:4])} 0 1|{result}"])
    return games


def read_games(path):
    """
    Reads positions grouped by game from a PGN or labeled EPD file.
    @param path (str) .pgn or .epd file
    @return (list[list[str]]) per-group "fen|result" lines
    """
    return epd_to_games(path) if path.endswith(".epd") else pgn_to_games(path)


def load(lines, nparams):
    """
    Runs the engine's trace mode and builds the tapered design matrix.
    @param lines (list[str]) "fen|result" lines
    @param nparams (int) number of eval parameters
    @return (tuple) sparse matrix over mg and eg columns, results
    """
    text = subprocess.run([ENGINE, "trace"], input="\n".join(lines), capture_output=True, text=True).stdout
    rows, cols, vals, res = [], [], [], []
    for r, line in enumerate(text.splitlines()):
        parts = line.split()
        res.append(float(parts[0]))
        ph = int(parts[1]) / 24
        for tok in parts[2:]:
            i, c = map(int, tok.split(":"))
            rows += [r, r]
            cols += [i, nparams + i]
            vals += [c * ph, c * (1 - ph)]
    return sparse.csr_matrix((vals, (rows, cols)), shape=(len(res), 2 * nparams)), np.array(res)


def sigmoid(e, k):
    """
    Maps centipawns to an expected score.
    @param e (ndarray) evals
    @param k (float) scale
    @return (ndarray) expected scores
    """
    return 1 / (1 + np.power(10.0, -k * e / 400))


def error(X, y, theta, k):
    """
    Mean squared error between predicted and actual results.
    @param X (csr_matrix) design matrix
    @param y (ndarray) results
    @param theta (ndarray) parameters
    @param k (float) scale
    @return (float) error
    """
    return np.mean((y - sigmoid(X @ theta, k)) ** 2)


def tune(X, y, theta0, k, lam, free, iters=2000, lr=1.0):
    """
    Minimizes mean squared error plus an L2 pull toward the starting parameters, with Adam.
    @param X (csr_matrix) design matrix
    @param y (ndarray) results
    @param theta0 (ndarray) starting parameters
    @param k (float) scale
    @param lam (float) L2 strength
    @param free (ndarray) 1 for parameters that may change, 0 for frozen
    @param iters (int) Adam steps
    @param lr (float) step size in centipawns
    @return (ndarray) tuned parameters
    """
    theta = theta0.copy()
    XT = X.T.tocsr()
    m = np.zeros_like(theta)
    v = np.zeros_like(theta)
    for t in range(1, iters + 1):
        s = sigmoid(X @ theta, k)
        g = (XT @ ((s - y) * s * (1 - s)) * (2 * k * np.log(10) / 400 / len(y)) + 2 * lam * (theta - theta0)) * free
        m = 0.9 * m + 0.1 * g
        v = 0.999 * v + 0.001 * g * g
        theta = theta - lr * (m / (1 - 0.9**t)) / (np.sqrt(v / (1 - 0.999**t)) + 1e-12)
    return theta


def anchor(theta, theta0, X, groups):
    """
    Shifts each mobility table so its usage-weighted average is unchanged, keeping piece values fixed.
    @param theta (ndarray) tuned parameters, modified in place
    @param theta0 (ndarray) starting parameters
    @param X (csr_matrix) design matrix
    @param groups (list[str]) group name per parameter
    """
    n = len(groups)
    use = np.asarray(abs(X).sum(axis=0)).ravel()
    for g in {x for x in groups if x.startswith("mobility")}:
        for off in (0, n):
            idx = np.array([off + i for i, x in enumerate(groups) if x == g])
            if use[idx].sum():
                theta[idx] -= np.average(theta[idx] - theta0[idx], weights=use[idx])


def main():
    """
    Tunes eval parameters on PGN games or labeled EPD; usage: tune.py [--freeze group,...] data.{pgn,epd}... out.txt
    """
    args = sys.argv[1:]
    frozen = set()
    if args[0] == "--freeze":
        frozen = set(args[1].split(","))
        args = args[2:]
    pgns, out = args[:-1], args[-1]
    rows = [l.split() for l in subprocess.run([ENGINE, "params"], capture_output=True, text=True).stdout.splitlines()]
    n = len(rows)
    mask = np.array([r[0] not in frozen for r in rows], dtype=float)
    free = np.concatenate([mask, mask])
    theta0 = np.array([int(r[1]) for r in rows] + [int(r[2]) for r in rows], dtype=float)
    games = [g for p in pgns for g in read_games(p)]
    X, y = load([l for i, g in enumerate(games) if i % 10 for l in g], n)
    Xh, yh = load([l for i, g in enumerate(games) if not i % 10 for l in g], n)
    k = min(np.arange(0.2, 3.0, 0.02), key=lambda k: error(X, y, theta0, k))
    print(f"{len(y)} train, {len(yh)} holdout, {int(mask.sum())} free params, K {k:.2f}", file=sys.stderr)
    print(f"start: train {error(X, y, theta0, k):.6f} holdout {error(Xh, yh, theta0, k):.6f}", file=sys.stderr)
    best = None
    for lam in (0, 1e-8, 1e-7):
        cand = tune(X, y, theta0, k, lam, free)
        h = error(Xh, yh, cand, k)
        print(f"lambda {lam:g}: train {error(X, y, cand, k):.6f} holdout {h:.6f}", file=sys.stderr)
        if best is None or h < best[0]:
            best = (h, lam, cand)
    theta = best[2]
    anchor(theta, theta0, X, [r[0] for r in rows])
    print(f"anchored: holdout {error(Xh, yh, theta, k):.6f}", file=sys.stderr)
    print(f"chose lambda {best[1]:g}", file=sys.stderr)
    pairs = [f"{{{round(theta[i])}, {round(theta[n + i])}}}" for i in range(n)]
    body = ",\n    ".join(", ".join(pairs[i:i + 8]) for i in range(0, n, 8))
    open(out, "w").write(f"const Score PARAMS[NPARAMS] = {{\n    {body}}};\n")


if __name__ == "__main__":
    main()
