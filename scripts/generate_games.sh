#!/usr/bin/env bash
source "$(dirname "$0")/common.sh"
TC="${TC:-2+0.02}"
GAMES="${GAMES:-5000}"
make -s OUT=bilota-gen
run_fastchess -engine cmd=./bilota-gen name=a -engine cmd=./bilota-gen name=b \
  -rounds $((GAMES / 2)) -repeat -ratinginterval 500 "${ADJUDICATE[@]}" -pgnout file=datagen.pgn
