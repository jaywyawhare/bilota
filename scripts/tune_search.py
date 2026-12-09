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
    output = subprocess.run([ENGINE], input="uci\nquit\n", capture_output=True, text=True).stdout
    fixed = {"Hash", "Threads", "Move Overhead"}
    found = re.findall(r"option name (\w+) type spin default (-?\d+) min (-?\d+) max (-?\d+)", output)
    return {name: [int(value), int(low), int(high)] for name, value, low, high in found if name not in fixed}


def play(plus, minus, pairs, tc):
    """
    Plays game pairs between two parameter sets through run_fastchess in scripts/common.sh.
    @param plus (dict) option values of the first engine
    @param minus (dict) option values of the second engine
    @param pairs (int) game pairs, each opening played with both colors
    @param tc (str) time control
    @return (int) first engine's wins minus losses
    """
    option_args = lambda values: [f"option.{name}={round(value)}" for name, value in values.items()]
    args = ["-engine", f"cmd={ENGINE}", "name=plus", *option_args(plus), "-engine", f"cmd={ENGINE}", "name=minus", *option_args(minus),
            "-rounds", str(pairs), "-repeat"]
    script = 'source scripts/common.sh && run_fastchess "$@" "${ADJUDICATE[@]}"'
    output = subprocess.run(["bash", "-c", script, "scripts/tune_search.py", *args], capture_output=True, text=True,
                            env={**os.environ, "TC": tc}).stdout
    scores = re.findall(r"Wins: (\d+), Losses: (\d+)", output)
    return int(scores[-1][0]) - int(scores[-1][1]) if scores else 0


def main():
    """
    Tunes the engine's search options with SPSA; usage: tune_search.py [iterations] [tc]. Resumes from spsa_state.json.
    """
    iterations = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    tc = sys.argv[2] if len(sys.argv) > 2 else "5+0.05"
    pairs = max(1, os.cpu_count() - 2)
    params = tunables()
    state = json.load(open(STATE)) if os.path.exists(STATE) else {"k": 0, "theta": {name: spec[0] for name, spec in params.items()}}
    c_end = {name: max(1.0, (spec[2] - spec[1]) / 20) for name, spec in params.items()}
    big_a = 0.1 * iterations
    while state["k"] < iterations:
        step = state["k"] + 1
        theta = state["theta"]
        delta = {name: random.choice((-1, 1)) for name in params}
        c_k = {name: c_end[name] * iterations**GAMMA / step**GAMMA for name in params}
        clamp = lambda name, value: min(max(value, params[name][1]), params[name][2])
        plus = {name: clamp(name, theta[name] + c_k[name] * delta[name]) for name in params}
        minus = {name: clamp(name, theta[name] - c_k[name] * delta[name]) for name in params}
        result = play(plus, minus, pairs, tc)
        for name in params:
            a_k = R_END * c_end[name] ** 2 * (big_a + iterations) ** ALPHA / (big_a + step) ** ALPHA
            theta[name] = clamp(name, theta[name] + a_k / c_k[name] * result * delta[name])
        state["k"] = step
        json.dump(state, open(STATE + ".tmp", "w"), indent=1)
        os.replace(STATE + ".tmp", STATE)
        print(f"iter {step} result {result:+d} " + " ".join(f"{name}={round(value)}" for name, value in theta.items()), flush=True)


if __name__ == "__main__":
    main()
