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
    with open(path) as handle:
        while game := chess.pgn.read_game(handle):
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
    with open(path) as handle:
        for line in handle:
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
    output = subprocess.run([ENGINE, "trace"], input="\n".join(lines), capture_output=True, text=True).stdout
    row_ids, col_ids, values, results = [], [], [], []
    for row, line in enumerate(output.splitlines()):
        parts = line.split()
        results.append(float(parts[0]))
        phase = int(parts[1]) / 24
        for token in parts[2:]:
            index, coef = map(int, token.split(":"))
            row_ids += [row, row]
            col_ids += [index, nparams + index]
            values += [coef * phase, coef * (1 - phase)]
    return sparse.csr_matrix((values, (row_ids, col_ids)), shape=(len(results), 2 * nparams)), np.array(results)


def sigmoid(evals, k):
    """
    Maps centipawns to an expected score.
    @param evals (ndarray) evals
    @param k (float) scale
    @return (ndarray) expected scores
    """
    return 1 / (1 + np.power(10.0, -k * evals / 400))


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


def tune(X, y, theta0, k, l2, free, iterations=2000, learning_rate=1.0):
    """
    Minimizes mean squared error plus an L2 pull toward the starting parameters, with Adam.
    @param X (csr_matrix) design matrix
    @param y (ndarray) results
    @param theta0 (ndarray) starting parameters
    @param k (float) scale
    @param l2 (float) L2 strength
    @param free (ndarray) 1 for parameters that may change, 0 for frozen
    @param iterations (int) Adam steps
    @param learning_rate (float) step size in centipawns
    @return (ndarray) tuned parameters
    """
    theta = theta0.copy()
    XT = X.T.tocsr()
    first_moment = np.zeros_like(theta)
    second_moment = np.zeros_like(theta)
    for step in range(1, iterations + 1):
        predicted = sigmoid(X @ theta, k)
        gradient = (XT @ ((predicted - y) * predicted * (1 - predicted)) * (2 * k * np.log(10) / 400 / len(y)) + 2 * l2 * (theta - theta0)) * free
        first_moment = 0.9 * first_moment + 0.1 * gradient
        second_moment = 0.999 * second_moment + 0.001 * gradient * gradient
        theta = theta - learning_rate * (first_moment / (1 - 0.9**step)) / (np.sqrt(second_moment / (1 - 0.999**step)) + 1e-12)
    return theta


def anchor(theta, theta0, X, groups):
    """
    Shifts each mobility table so its usage-weighted average is unchanged, keeping piece values fixed.
    @param theta (ndarray) tuned parameters, modified in place
    @param theta0 (ndarray) starting parameters
    @param X (csr_matrix) design matrix
    @param groups (list[str]) group name per parameter
    """
    count = len(groups)
    usage = np.asarray(abs(X).sum(axis=0)).ravel()
    for group in {name for name in groups if name.startswith("mobility")}:
        for offset in (0, count):
            indices = np.array([offset + i for i, name in enumerate(groups) if name == group])
            if usage[indices].sum():
                theta[indices] -= np.average(theta[indices] - theta0[indices], weights=usage[indices])


def main():
    """
    Tunes eval parameters on PGN games or labeled EPD; usage: tune_eval.py [--freeze group,...] data.{pgn,epd}... out.txt
    """
    args = sys.argv[1:]
    frozen = set()
    if args[0] == "--freeze":
        frozen = set(args[1].split(","))
        args = args[2:]
    data_files, output_path = args[:-1], args[-1]
    rows = [line.split() for line in subprocess.run([ENGINE, "params"], capture_output=True, text=True).stdout.splitlines()]
    count = len(rows)
    mask = np.array([row[0] not in frozen for row in rows], dtype=float)
    free = np.concatenate([mask, mask])
    theta0 = np.array([int(row[1]) for row in rows] + [int(row[2]) for row in rows], dtype=float)
    games = [game for path in data_files for game in read_games(path)]
    X, y = load([line for index, game in enumerate(games) if index % 10 for line in game], count)
    X_holdout, y_holdout = load([line for index, game in enumerate(games) if not index % 10 for line in game], count)
    k = min(np.arange(0.2, 3.0, 0.02), key=lambda k: error(X, y, theta0, k))
    print(f"{len(y)} train, {len(y_holdout)} holdout, {int(mask.sum())} free params, K {k:.2f}", file=sys.stderr)
    print(f"start: train {error(X, y, theta0, k):.6f} holdout {error(X_holdout, y_holdout, theta0, k):.6f}", file=sys.stderr)
    best = None
    for l2 in (0, 1e-8, 1e-7):
        candidate = tune(X, y, theta0, k, l2, free)
        holdout_error = error(X_holdout, y_holdout, candidate, k)
        print(f"lambda {l2:g}: train {error(X, y, candidate, k):.6f} holdout {holdout_error:.6f}", file=sys.stderr)
        if best is None or holdout_error < best[0]:
            best = (holdout_error, l2, candidate)
    theta = best[2]
    anchor(theta, theta0, X, [row[0] for row in rows])
    print(f"anchored: holdout {error(X_holdout, y_holdout, theta, k):.6f}", file=sys.stderr)
    print(f"chose lambda {best[1]:g}", file=sys.stderr)
    pairs = [f"{{{round(theta[index])}, {round(theta[count + index])}}}" for index in range(count)]
    body = ",\n    ".join(", ".join(pairs[index:index + 8]) for index in range(0, count, 8))
    open(output_path, "w").write(f"const Score PARAMS[PARAM_COUNT] = {{\n    {body}}};\n")


if __name__ == "__main__":
    main()
