#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
TC="${TC:-10+0.1}"
ROUNDS="${ROUNDS:-50}"
ENGINE="${ENGINE:-./bilota}"
[ "$ENGINE" = ./bilota ] && make -s
args=()
for elo in ${LEVELS:-2000 2400 2800}; do
  args+=(-engine cmd="$(which stockfish)" name="SF$elo" option.UCI_LimitStrength=true option.UCI_Elo=$elo "option.Move Overhead=100")
done
run_fastchess -engine cmd="$ENGINE" name=bilota "${args[@]}" \
  -tournament gauntlet -rounds "$ROUNDS" -games 2 -repeat \
  -ratinginterval 100 -pgnout file=rate.pgn
