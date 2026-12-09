import json
import os
import random
import re
import subprocess
import sys

ENGINE = "./bilota"
STATE = "spsa_state.json"
ALPHA, GAMMA, R_END = 0.602, 0.101, 0.002


def tunables():
    """
    Reads every spin option the engine lists after its fixed options.
    @return (dict) name to [value, min, max]
    """
    out = subprocess.run([ENGINE], input="uci\nquit\n", capture_output=True, text=True).stdout
    fixed = {"Hash", "Threads", "Move Overhead"}
    found = re.findall(r"option name (\w+) type spin default (-?\d+) min (-?\d+) max (-?\d+)", out)
    return {n: [int(v), int(lo), int(hi)] for n, v, lo, hi in found if n not in fixed}


def play(plus, minus, pairs, tc):
    """
    Plays game pairs between two parameter sets through run_fastchess in scripts/lib.sh.
    @param plus (dict) option values of the first engine
    @param minus (dict) option values of the second engine
    @param pairs (int) game pairs, each opening played with both colors
    @param tc (str) time control
    @return (int) first engine's wins minus losses
    """
    opts = lambda vals: [f"option.{n}={round(v)}" for n, v in vals.items()]
    args = ["-engine", f"cmd={ENGINE}", "name=plus", *opts(plus), "-engine", f"cmd={ENGINE}", "name=minus", *opts(minus),
            "-rounds", str(pairs), "-repeat"]
    script = 'source scripts/lib.sh && run_fastchess "$@" "${ADJUDICATE[@]}"'
    out = subprocess.run(["bash", "-c", script, "scripts/spsa.py", *args], capture_output=True, text=True,
                         env={**os.environ, "TC": tc}).stdout
    m = re.findall(r"Wins: (\d+), Losses: (\d+)", out)
    return int(m[-1][0]) - int(m[-1][1]) if m else 0


def main():
    """
    Tunes the engine's search options with SPSA; usage: spsa.py [iterations] [tc]. Resumes from spsa_state.json.
    """
    iters = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    tc = sys.argv[2] if len(sys.argv) > 2 else "5+0.05"
    pairs = max(1, os.cpu_count() - 2)
    params = tunables()
    state = json.load(open(STATE)) if os.path.exists(STATE) else {"k": 0, "theta": {n: p[0] for n, p in params.items()}}
    c_end = {n: max(1.0, (p[2] - p[1]) / 20) for n, p in params.items()}
    big_a = 0.1 * iters
    while state["k"] < iters:
        k = state["k"] + 1
        theta = state["theta"]
        delta = {n: random.choice((-1, 1)) for n in params}
        ck = {n: c_end[n] * iters**GAMMA / k**GAMMA for n in params}
        clamp = lambda n, v: min(max(v, params[n][1]), params[n][2])
        plus = {n: clamp(n, theta[n] + ck[n] * delta[n]) for n in params}
        minus = {n: clamp(n, theta[n] - ck[n] * delta[n]) for n in params}
        result = play(plus, minus, pairs, tc)
        for n in params:
            a_k = R_END * c_end[n] ** 2 * (big_a + iters) ** ALPHA / (big_a + k) ** ALPHA
            theta[n] = clamp(n, theta[n] + a_k / ck[n] * result * delta[n])
        state["k"] = k
        json.dump(state, open(STATE + ".tmp", "w"), indent=1)
        os.replace(STATE + ".tmp", STATE)
        print(f"iter {k} result {result:+d} " + " ".join(f"{n}={round(v)}" for n, v in theta.items()), flush=True)


if __name__ == "__main__":
    main()
