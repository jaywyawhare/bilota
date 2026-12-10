#pragma once

#include <string>
#include <vector>

#include "position.h"

enum { TB_LOSS = -2, TB_BLESSED_LOSS, TB_DRAW, TB_CURSED_WIN, TB_WIN };
constexpr int TB_WIN_SCORE = 30000, TB_WIN_BOUND = TB_WIN_SCORE - MAX_PLY;

extern int tablebasePieces, syzygyProbeDepth, syzygyProbeLimit;
extern bool syzygy50MoveRule;

int initTablebases(const std::string &paths);
std::vector<std::string> tablebaseNames();
bool probeWdl(const Position &pos, int &wdl);
bool probeDtz(const Position &pos, int &dtz);
bool probeRoot(const Position &pos, MoveList &moves, int &score);
