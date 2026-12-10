#include "syzygy.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <unordered_map>

int tablebasePieces = 0, syzygyProbeDepth = 1, syzygyProbeLimit = 7;
bool syzygy50MoveRule = true;

enum { WDL_FILE, DTZ_FILE };
enum { PROBE_FAIL, PROBE_OK, PROBE_OTHER_SIDE };
enum { DTZ_BLACK_TO_MOVE = 1, DTZ_MAPPED = 2, DTZ_WIN_PLIES = 4, DTZ_LOSS_PLIES = 8, DTZ_WIDE = 16, SINGLE_VALUE = 128 };
static const uint8_t MAGIC[2][4] = {{0x71, 0xE8, 0x23, 0x5D}, {0xD7, 0x66, 0x0C, 0xA5}};
static const char *const PIECE_LETTERS = "PNBRQK";
#ifdef _WIN32
static const char *const PATH_SEPARATORS = ";";
#else
static const char *const PATH_SEPARATORS = ":;";
#endif

static U64 BINOMIAL[8][65];
static int PAWN_RANK_ORDER[64], LEAD_PAWN_INDEX[6][64], LEAD_PAWN_SIZE[6][4], TRIANGLE[64], BELOW_DIAGONAL[64], KING_PAIR[10][64];

struct Part {
    uint8_t pieces[8] = {};
    int groupLength[8] = {}, flags = 0, constant = 0, minLength = 0, mapOffset[4] = {};
    U64 groupFactor[8] = {}, blockSize = 0, span = 0, sparseCount = 0, blockLengthCount = 0, blocks = 0;
    const uint8_t *sparse = nullptr, *blockLengths = nullptr, *data = nullptr, *lowest = nullptr, *pairs = nullptr;
    std::vector<U64> base;
    std::vector<int> symbolLength;
};

struct TableFile {
    std::once_flag once;
    bool ready = false;
    const uint8_t *bytes = nullptr, *map = nullptr;
    size_t size = 0;
    Part parts[2][4];
    ~TableFile();
};

struct Table {
    std::string name, path;
    U64 key = 0, mirroredKey = 0;
    int pieceCount = 0, pawnCount[2] = {};
    bool hasPawns = false, uniquePieces = false, symmetric = false;
    TableFile files[2];
};

#ifdef _WIN32
/**
 * Maps a file read-only into memory.
 * @param path (const std::string&) file path
 * @param size (size_t&) receives the file size
 * @return (const uint8_t*) mapped bytes, nullptr when the file is missing or empty
 */
static const uint8_t *mapFile(const std::string &path, size_t &size) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return nullptr;
    LARGE_INTEGER length;
    HANDLE mapping = GetFileSizeEx(file, &length) && length.QuadPart ? CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr) : nullptr;
    CloseHandle(file);
    if (!mapping) return nullptr;
    void *bytes = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(mapping);
    size = (size_t)length.QuadPart;
    return static_cast<const uint8_t *>(bytes);
}

TableFile::~TableFile() { if (bytes) UnmapViewOfFile(bytes); }
#else
/**
 * Maps a file read-only into memory.
 * @param path (const std::string&) file path
 * @param size (size_t&) receives the file size
 * @return (const uint8_t*) mapped bytes, nullptr when the file is missing or empty
 */
static const uint8_t *mapFile(const std::string &path, size_t &size) {
    int descriptor = open(path.c_str(), O_RDONLY);
    if (descriptor < 0) return nullptr;
    struct stat info;
    void *bytes = fstat(descriptor, &info) || !info.st_size ? MAP_FAILED : mmap(nullptr, info.st_size, PROT_READ, MAP_SHARED, descriptor, 0);
    close(descriptor);
    size = info.st_size;
    return bytes == MAP_FAILED ? nullptr : static_cast<const uint8_t *>(bytes);
}

TableFile::~TableFile() { if (bytes) munmap(const_cast<uint8_t *>(bytes), size); }
#endif

static std::vector<std::unique_ptr<Table>> tables;
static std::unordered_map<U64, Table *> tableByKey;

static uint16_t read16(const uint8_t *bytes) { uint16_t value; memcpy(&value, bytes, 2); return value; }
static uint32_t read32(const uint8_t *bytes) { uint32_t value; memcpy(&value, bytes, 4); return value; }
static uint32_t readBig32(const uint8_t *bytes) { return __builtin_bswap32(read32(bytes)); }
static U64 readBig64(const uint8_t *bytes) { U64 value; memcpy(&value, bytes, 8); return __builtin_bswap64(value); }
static int diagonalOffset(int sq) { return sq / 8 - sq % 8; }
static int transpose(int sq) { return ((sq >> 3) | (sq << 3)) & 63; }
static int signOf(int value) { return (value > 0) - (value < 0); }

/**
 * Builds the binomial, pawn and king placement tables that turn piece squares into a table index.
 */
static void initIndexTables() {
    for (int n = 0; n <= 64; n++)
        for (int k = 0; k < 8; k++) BINOMIAL[k][n] = !k ? 1 : n ? BINOMIAL[k - 1][n - 1] + BINOMIAL[k][n - 1] : 0;
    int below = 0, triangle = 0;
    std::fill(std::begin(TRIANGLE), std::end(TRIANGLE), -1);
    for (int sq = 0; sq < 64; sq++) {
        if (diagonalOffset(sq) < 0) BELOW_DIAGONAL[sq] = below++;
        if (diagonalOffset(sq) < 0 && sq % 8 <= 3 && sq / 8 <= 3) TRIANGLE[sq] = triangle++;
    }
    for (int sq : {0, 9, 18, 27}) TRIANGLE[sq] = triangle++;
    int code = 0;
    std::vector<std::pair<int, int>> bothOnDiagonal;
    for (int lead = 0; lead < 10; lead++)
        for (int first = 0; first < 64; first++) {
            if (TRIANGLE[first] != lead) continue;
            for (int second = 0; second < 64; second++) {
                if (first == second || (KING_ATTACKS[first] & squareBit(second))) continue;
                if (!diagonalOffset(first) && diagonalOffset(second) > 0) continue;
                if (!diagonalOffset(first) && !diagonalOffset(second)) bothOnDiagonal.push_back({lead, second});
                else KING_PAIR[lead][second] = code++;
            }
        }
    for (auto [lead, second] : bothOnDiagonal) KING_PAIR[lead][second] = code++;
    int available = 47;
    for (int count = 1; count <= 5; count++)
        for (int file = 0; file < 4; file++) {
            U64 index = 0;
            for (int rank = 1; rank <= 6; rank++) {
                int sq = rank * 8 + file;
                if (count == 1) { PAWN_RANK_ORDER[sq] = available--; PAWN_RANK_ORDER[sq ^ 7] = available--; }
                LEAD_PAWN_INDEX[count][sq] = (int)index;
                index += BINOMIAL[count - 1][PAWN_RANK_ORDER[sq]];
            }
            LEAD_PAWN_SIZE[count][file] = (int)index;
        }
}

/**
 * Material signature from piece counts, with the colors optionally swapped.
 * @param counts (const int[2][6]) pieces per color and type
 * @param swapColors (bool) read black as white
 * @return (U64) signature
 */
static U64 materialKey(const int counts[2][6], bool swapColors) {
    U64 key = 0;
    for (int color : {WHITE, BLACK})
        for (int type = PAWN; type < KING; type++) key += (U64)counts[color ^ swapColors][type] << (4 * (type + 5 * color));
    return key;
}

/**
 * Material signature of a position.
 * @param pos (const Position&) position
 * @return (U64) signature, white as the first side
 */
static U64 positionKey(const Position &pos) {
    int counts[2][6];
    for (int color : {WHITE, BLACK})
        for (int type = PAWN; type <= KING; type++) counts[color][type] = popCount(pos.pieceBB[color][type]);
    return materialKey(counts, false);
}

/**
 * Splits a separated path list into its directories.
 * @param paths (const std::string&) directories joined by ':' or ';'
 * @return (std::vector<std::string>) the directories
 */
static std::vector<std::string> splitPaths(const std::string &paths) {
    std::vector<std::string> directories;
    std::string current;
    for (char symbol : paths + PATH_SEPARATORS[0])
        if (strchr(PATH_SEPARATORS, symbol)) { if (!current.empty()) directories.push_back(current); current.clear(); }
        else current += symbol;
    return directories;
}

/**
 * Registers a table from a file name such as KRPvKR if the name is valid material.
 * @param name (const std::string&) material part of the file name
 * @param path (const std::string&) file path without extension
 */
static void registerTable(const std::string &name, const std::string &path) {
    size_t split = name.find('v');
    if (split == std::string::npos || name.size() > 8 || name.find('v', split + 1) != std::string::npos) return;
    int counts[2][6] = {};
    for (size_t i = 0; i < name.size(); i++) {
        if (i == split) continue;
        const char *letter = strchr(PIECE_LETTERS, name[i]);
        if (!letter) return;
        counts[i > split][letter - PIECE_LETTERS]++;
    }
    if (counts[WHITE][KING] != 1 || counts[BLACK][KING] != 1) return;
    U64 key = materialKey(counts, false);
    if (tableByKey.count(key)) return;
    auto table = std::make_unique<Table>();
    table->name = name; table->path = path;
    table->key = key; table->mirroredKey = materialKey(counts, true);
    table->symmetric = table->key == table->mirroredKey;
    table->pieceCount = (int)name.size() - 1;
    for (int color : {WHITE, BLACK})
        for (int type = PAWN; type < KING; type++) table->uniquePieces |= counts[color][type] == 1;
    table->hasPawns = counts[WHITE][PAWN] || counts[BLACK][PAWN];
    if (table->hasPawns) {
        int lead = !counts[BLACK][PAWN] || (counts[WHITE][PAWN] && counts[BLACK][PAWN] >= counts[WHITE][PAWN]) ? WHITE : BLACK;
        table->pawnCount[0] = counts[lead][PAWN];
        table->pawnCount[1] = counts[lead ^ 1][PAWN];
    }
    tableByKey[table->key] = table.get();
    tableByKey[table->mirroredKey] = table.get();
    tablebasePieces = std::max(tablebasePieces, table->pieceCount);
    tables.push_back(std::move(table));
}

/**
 * Drops loaded tables and scans the given directories for .rtbw files; tables open lazily on first probe.
 * @param paths (const std::string&) directories joined by ':' or ';', empty to disable
 * @return (int) number of tables found
 */
int initTablebases(const std::string &paths) {
    static bool indexReady = false;
    if (!indexReady) { initIndexTables(); indexReady = true; }
    tableByKey.clear();
    tables.clear();
    tablebasePieces = 0;
    for (const std::string &directory : splitPaths(paths)) {
        std::error_code error;
        std::vector<std::filesystem::path> files;
        for (const auto &entry : std::filesystem::directory_iterator(directory, error))
            if (entry.path().extension() == ".rtbw") files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        for (const auto &file : files) registerTable(file.stem().string(), (file.parent_path() / file.stem()).string());
    }
    return (int)tables.size();
}

/**
 * Names of the registered tables, such as KQvK.
 * @return (std::vector<std::string>) table names in scan order
 */
std::vector<std::string> tablebaseNames() {
    std::vector<std::string> names;
    for (auto &table : tables) names.push_back(table->name);
    return names;
}

/**
 * Splits a part's piece sequence into encoding groups and computes each group's index multiplier.
 * @param table (const Table&) table
 * @param part (Part&) part whose pieces are set
 * @param order (const int[2]) encoding slot of the leading group and of the second pawn group
 * @param file (int) leading pawn file, 0 to 3
 */
static void setGroups(const Table &table, Part &part, const int order[2], int file) {
    int groups = 0, firstLength = table.hasPawns ? 0 : table.uniquePieces ? 3 : 2;
    part.groupLength[0] = 1;
    for (int i = 1; i < table.pieceCount; i++)
        if (--firstLength > 0 || part.pieces[i] == part.pieces[i - 1]) part.groupLength[groups]++;
        else part.groupLength[++groups] = 1;
    part.groupLength[++groups] = 0;
    bool bothPawns = table.hasPawns && table.pawnCount[1];
    int next = bothPawns ? 2 : 1, freeSquares = 64 - part.groupLength[0] - (bothPawns ? part.groupLength[1] : 0);
    U64 factor = 1;
    for (int slot = 0; next < groups || slot == order[0] || slot == order[1]; slot++)
        if (slot == order[0]) {
            part.groupFactor[0] = factor;
            factor *= table.hasPawns ? LEAD_PAWN_SIZE[part.groupLength[0]][file] : table.uniquePieces ? 31332 : 462;
        } else if (slot == order[1]) {
            part.groupFactor[1] = factor;
            factor *= BINOMIAL[part.groupLength[1]][48 - part.groupLength[0]];
        } else {
            part.groupFactor[next] = factor;
            factor *= BINOMIAL[part.groupLength[next]][freeSquares];
            freeSquares -= part.groupLength[next++];
        }
    part.groupFactor[groups] = factor;
}

static int leftSymbol(const Part &part, int symbol) { const uint8_t *pair = part.pairs + 3 * symbol; return ((pair[1] & 0xF) << 8) | pair[0]; }
static int rightSymbol(const Part &part, int symbol) { const uint8_t *pair = part.pairs + 3 * symbol; return (pair[2] << 4) | (pair[1] >> 4); }

/**
 * Number of values a compressed symbol expands to, minus one, filled in on first use.
 * @param part (Part&) part holding the pair tree
 * @param symbol (int) symbol
 * @return (int) expanded length minus one
 */
static int symbolLength(Part &part, int symbol) {
    if (part.symbolLength[symbol] >= 0) return part.symbolLength[symbol];
    part.symbolLength[symbol] = 0;
    if (rightSymbol(part, symbol) != 0xFFF)
        part.symbolLength[symbol] = symbolLength(part, leftSymbol(part, symbol)) + symbolLength(part, rightSymbol(part, symbol)) + 1;
    return part.symbolLength[symbol];
}

/**
 * Reads a part's block layout and canonical Huffman code description.
 * @param part (Part&) part to fill
 * @param bytes (const uint8_t*) start of the description
 * @return (const uint8_t*) first byte after it
 */
static const uint8_t *readSizes(Part &part, const uint8_t *bytes) {
    part.flags = *bytes++;
    if (part.flags & SINGLE_VALUE) { part.constant = *bytes++; return bytes; }
    int groups = 0;
    while (part.groupLength[groups]) groups++;
    part.blockSize = 1ULL << bytes[0];
    part.span = 1ULL << bytes[1];
    part.sparseCount = (part.groupFactor[groups] + part.span - 1) / part.span;
    part.blocks = read32(bytes + 3);
    part.blockLengthCount = part.blocks + bytes[2];
    int maxLength = bytes[7], lengths = maxLength - bytes[8] + 1;
    part.minLength = bytes[8];
    part.lowest = bytes + 9;
    part.base.assign(lengths, 0);
    for (int i = lengths - 2; i >= 0; i--) part.base[i] = (part.base[i + 1] + read16(part.lowest + 2 * i) - read16(part.lowest + 2 * i + 2)) / 2;
    for (int i = 0; i < lengths; i++) part.base[i] <<= 64 - i - part.minLength;
    bytes += 9 + 2 * lengths;
    int symbols = read16(bytes);
    part.pairs = bytes + 2;
    part.symbolLength.assign(symbols, -1);
    for (int symbol = 0; symbol < symbols; symbol++) symbolLength(part, symbol);
    return part.pairs + 3 * symbols + (symbols & 1);
}

/**
 * Maps a table file and reads its header, piece order, group layout and block pointers.
 * @param table (const Table&) table
 * @param file (TableFile&) file to fill
 * @param type (int) WDL_FILE or DTZ_FILE
 * @return (bool) true when the file is present and well formed
 */
static bool loadFile(const Table &table, TableFile &file, int type) {
    file.bytes = mapFile(table.path + (type == WDL_FILE ? ".rtbw" : ".rtbz"), file.size);
    if (!file.bytes || file.size < 16) return false;
    const uint8_t *start = file.bytes, *bytes = start + 4;
    if (memcmp(start, MAGIC[type], 4) || bool(*bytes & 2) != table.hasPawns) return false;
    if (type == WDL_FILE && bool(*bytes & 1) == table.symmetric) return false;
    bytes++;
    int sides = type == WDL_FILE && !table.symmetric ? 2 : 1, files = table.hasPawns ? 4 : 1;
    bool bothPawns = table.hasPawns && table.pawnCount[1];
    for (int f = 0; f < files; f++) {
        int order[2][2] = {{bytes[0] & 0xF, bothPawns ? bytes[1] & 0xF : 0xF}, {bytes[0] >> 4, bothPawns ? bytes[1] >> 4 : 0xF}};
        bytes += 1 + bothPawns;
        for (int k = 0; k < table.pieceCount; k++)
            for (int side = 0; side < sides; side++) file.parts[side][f].pieces[k] = side ? bytes[k] >> 4 : bytes[k] & 0xF;
        bytes += table.pieceCount;
        for (int side = 0; side < sides; side++) setGroups(table, file.parts[side][f], order[side], f);
    }
    bytes += (bytes - start) & 1;
    for (int f = 0; f < files; f++)
        for (int side = 0; side < sides; side++) bytes = readSizes(file.parts[side][f], bytes);
    if (type == DTZ_FILE) {
        file.map = bytes;
        for (int f = 0; f < files; f++) {
            Part &part = file.parts[0][f];
            if (!(part.flags & DTZ_MAPPED)) continue;
            if (part.flags & DTZ_WIDE) bytes += (bytes - start) & 1;
            for (int i = 0; i < 4; i++)
                if (part.flags & DTZ_WIDE) { part.mapOffset[i] = (int)(bytes - file.map) + 2; bytes += 2 + 2 * read16(bytes); }
                else { part.mapOffset[i] = (int)(bytes - file.map) + 1; bytes += 1 + bytes[0]; }
        }
        bytes += (bytes - start) & 1;
    }
    for (int f = 0; f < files; f++)
        for (int side = 0; side < sides; side++) { file.parts[side][f].sparse = bytes; bytes += 6 * file.parts[side][f].sparseCount; }
    for (int f = 0; f < files; f++)
        for (int side = 0; side < sides; side++) { file.parts[side][f].blockLengths = bytes; bytes += 2 * file.parts[side][f].blockLengthCount; }
    for (int f = 0; f < files; f++)
        for (int side = 0; side < sides; side++) {
            bytes = start + ((bytes - start + 63) & ~63);
            file.parts[side][f].data = bytes;
            bytes += file.parts[side][f].blocks * file.parts[side][f].blockSize;
        }
    return bytes <= start + file.size;
}

/**
 * Decodes the stored value at an index: sparse index to block, then canonical Huffman symbols, then the pair tree.
 * @param part (const Part&) part
 * @param index (U64) position index
 * @return (int) stored value
 */
static int decompress(const Part &part, U64 index) {
    if (part.flags & SINGLE_VALUE) return part.constant;
    const uint8_t *sparse = part.sparse + 6 * (index / part.span);
    uint32_t block = read32(sparse);
    long long offset = (long long)read16(sparse + 4) + (long long)(index % part.span) - (long long)(part.span / 2);
    auto blockLength = [&](uint32_t at) { return (long long)read16(part.blockLengths + 2 * at); };
    while (offset < 0) offset += blockLength(--block) + 1;
    while (offset > blockLength(block)) offset -= blockLength(block++) + 1;
    const uint8_t *stream = part.data + block * part.blockSize;
    U64 bits = readBig64(stream);
    stream += 8;
    int available = 64, symbol;
    for (;;) {
        int length = 0;
        while (bits < part.base[length]) length++;
        symbol = (int)((bits - part.base[length]) >> (64 - length - part.minLength)) + read16(part.lowest + 2 * length);
        if (offset < part.symbolLength[symbol] + 1) break;
        offset -= part.symbolLength[symbol] + 1;
        length += part.minLength;
        bits <<= length;
        available -= length;
        if (available <= 32) { available += 32; bits |= (U64)readBig32(stream) << (64 - available); stream += 4; }
    }
    while (part.symbolLength[symbol]) {
        int left = leftSymbol(part, symbol);
        if (offset < part.symbolLength[left] + 1) symbol = left;
        else { offset -= part.symbolLength[left] + 1; symbol = rightSymbol(part, symbol); }
    }
    return leftSymbol(part, symbol);
}

/**
 * Index of the leading group when at least three unique pieces lead: the first in the a1-d1-d4 triangle, ties on the long diagonal resolved below it.
 * @param squares (const int*) the three leading squares, already mirrored
 * @return (U64) index below 31332
 */
static U64 uniqueIndex(const int *squares) {
    int adjust1 = squares[1] > squares[0], adjust2 = (squares[2] > squares[0]) + (squares[2] > squares[1]);
    if (diagonalOffset(squares[0])) return ((U64)TRIANGLE[squares[0]] * 63 + (squares[1] - adjust1)) * 62 + squares[2] - adjust2;
    if (diagonalOffset(squares[1])) return ((U64)6 * 63 + (squares[0] / 8) * 28 + BELOW_DIAGONAL[squares[1]]) * 62 + squares[2] - adjust2;
    if (diagonalOffset(squares[2])) return 6 * 63 * 62 + 4 * 28 * 62 + (squares[0] / 8) * 7 * 28 + (squares[1] / 8 - adjust1) * 28 + BELOW_DIAGONAL[squares[2]];
    return 6 * 63 * 62 + 4 * 28 * 62 + 4 * 7 * 28 + (squares[0] / 8) * 7 * 6 + (squares[1] / 8 - adjust1) * 6 + (squares[2] / 8 - adjust2);
}

/**
 * Turns a stored DTZ value into plies to the next capture or pawn move.
 * @param file (const TableFile&) DTZ file
 * @param part (const Part&) part the value came from
 * @param stored (int) decompressed value
 * @param wdl (int) result of the position, TB_LOSS to TB_WIN
 * @return (int) distance in plies, at least 1
 */
static int dtzPlies(const TableFile &file, const Part &part, int stored, int wdl) {
    static const int MAP_SLOT[5] = {1, 3, 0, 2, 0};
    if (part.flags & DTZ_MAPPED) {
        int offset = part.mapOffset[MAP_SLOT[wdl + 2]];
        stored = part.flags & DTZ_WIDE ? read16(file.map + offset + 2 * stored) : file.map[offset + stored];
    }
    bool inMoves = (wdl == TB_WIN && !(part.flags & DTZ_WIN_PLIES)) || (wdl == TB_LOSS && !(part.flags & DTZ_LOSS_PLIES)) || wdl == TB_CURSED_WIN || wdl == TB_BLESSED_LOSS;
    return (inMoves ? stored * 2 : stored) + 1;
}

/**
 * Looks a position up in its table without resolving captures or en passant.
 * @param pos (const Position&) position without castling rights
 * @param type (int) WDL_FILE or DTZ_FILE
 * @param wdl (int) for DTZ, the position's result
 * @param value (int&) WDL result, or DTZ in plies
 * @return (int) PROBE_OK, PROBE_FAIL, or PROBE_OTHER_SIDE when the DTZ file holds only the other side to move
 */
static int probeTable(const Position &pos, int type, int wdl, int &value) {
    if (popCount(pos.allPieces()) == 2) { value = 0; return PROBE_OK; }
    U64 key = positionKey(pos);
    auto found = tableByKey.find(key);
    if (found == tableByKey.end()) return PROBE_FAIL;
    Table &table = *found->second;
    TableFile &file = table.files[type];
    std::call_once(file.once, [&] { file.ready = loadFile(table, file, type); });
    if (!file.ready) return PROBE_FAIL;
    int flip = key != table.key || (table.symmetric && pos.side == BLACK), stm = flip ^ pos.side, squareFlip = flip ? 56 : 0;
    int squares[8], pieces[8], count = 0, leadCount = 0, pawnFile = 0;
    U64 leadPawns = 0;
    if (table.hasPawns) {
        int leadPiece = file.parts[0][0].pieces[0];
        leadPawns = pos.pieceBB[(leadPiece >> 3) ^ flip][PAWN];
        for (U64 pawns = leadPawns; pawns;) { squares[count] = popLowest(pawns) ^ squareFlip; pieces[count++] = leadPiece; }
        leadCount = count;
        int lead = 0;
        for (int i = 1; i < leadCount; i++)
            if (PAWN_RANK_ORDER[squares[i]] > PAWN_RANK_ORDER[squares[lead]]) lead = i;
        std::swap(squares[0], squares[lead]);
        pawnFile = std::min(squares[0] % 8, 7 - squares[0] % 8);
    }
    if (type == DTZ_FILE && (file.parts[0][pawnFile].flags & DTZ_BLACK_TO_MOVE) != stm && !(table.symmetric && !table.hasPawns)) return PROBE_OTHER_SIDE;
    for (U64 others = pos.allPieces() & ~leadPawns; others;) {
        int sq = popLowest(others), piece = pos.board[sq];
        squares[count] = sq ^ squareFlip;
        pieces[count++] = (piece % 6 + 1) | (((piece / 6) ^ flip) << 3);
    }
    const Part &part = file.parts[type == WDL_FILE ? stm : 0][pawnFile];
    for (int i = leadCount; i < count; i++)
        for (int j = i; j < count; j++)
            if (pieces[j] == part.pieces[i]) { std::swap(pieces[i], pieces[j]); std::swap(squares[i], squares[j]); break; }
    if (squares[0] % 8 > 3)
        for (int i = 0; i < count; i++) squares[i] ^= 7;
    U64 index;
    if (table.hasPawns) {
        index = LEAD_PAWN_INDEX[leadCount][squares[0]];
        std::stable_sort(squares + 1, squares + leadCount, [](int a, int b) { return PAWN_RANK_ORDER[a] < PAWN_RANK_ORDER[b]; });
        for (int i = 1; i < leadCount; i++) index += BINOMIAL[i][PAWN_RANK_ORDER[squares[i]]];
    } else {
        if (squares[0] / 8 > 3)
            for (int i = 0; i < count; i++) squares[i] ^= 56;
        for (int i = 0; i < part.groupLength[0]; i++) {
            if (!diagonalOffset(squares[i])) continue;
            if (diagonalOffset(squares[i]) > 0)
                for (int j = i; j < count; j++) squares[j] = transpose(squares[j]);
            break;
        }
        index = table.uniquePieces ? uniqueIndex(squares) : KING_PAIR[TRIANGLE[squares[0]]][squares[1]];
    }
    index *= part.groupFactor[0];
    int *group = squares + part.groupLength[0];
    bool secondPawns = table.hasPawns && table.pawnCount[1];
    for (int g = 1; part.groupLength[g]; g++) {
        int length = part.groupLength[g];
        std::sort(group, group + length);
        U64 combination = 0;
        for (int i = 0; i < length; i++) {
            int lower = 0;
            for (int *placed = squares; placed < group; placed++) lower += group[i] > *placed;
            combination += BINOMIAL[i + 1][group[i] - lower - (secondPawns ? 8 : 0)];
        }
        secondPawns = false;
        index += combination * part.groupFactor[g];
        group += length;
    }
    int stored = decompress(part, index);
    value = type == WDL_FILE ? stored - 2 : dtzPlies(file, part, stored, wdl);
    return PROBE_OK;
}

/**
 * WDL with captures, and optionally pawn moves, searched first, since tables leave those positions unreliable and hold no en passant.
 * @param pos (const Position&) position without castling rights
 * @param wdl (int&) result for the side to move
 * @param zeroingBest (bool&) set when a capture or pawn move achieves the result, so the stored DTZ is not needed
 * @param pawnMoves (bool) also search pawn moves
 * @return (bool) true on success
 */
static bool resolveWdl(const Position &pos, int &wdl, bool &zeroingBest, bool pawnMoves) {
    MoveList moves = legalMoves(pos);
    zeroingBest = false;
    if (!moves.size) { wdl = pos.inCheck() ? TB_LOSS : TB_DRAW; zeroingBest = true; return true; }
    int best = TB_LOSS - 1, searched = 0;
    for (int i = 0; i < moves.size; i++) {
        Move move = moves.list[i];
        if (pos.captured(move) < 0 && !(pawnMoves && pos.board[moveFrom(move)] % 6 == PAWN)) continue;
        searched++;
        Position child = pos;
        child.make(move);
        int value;
        bool childZeroing;
        if (!resolveWdl(child, value, childZeroing, false)) return false;
        best = std::max(best, -value);
        if (best == TB_WIN) { wdl = best; zeroingBest = true; return true; }
    }
    int stored = best;
    if (searched < moves.size && probeTable(pos, WDL_FILE, TB_DRAW, stored) != PROBE_OK) return false;
    if (best >= stored) { wdl = best; zeroingBest = best > TB_DRAW || searched == moves.size; }
    else wdl = stored;
    return true;
}

/**
 * DTZ a capture or pawn move earns before it is played, by the result it leads to.
 * @param wdl (int) result after the move, from the mover's view
 * @return (int) 1, 101, 0, -101 or -1
 */
static int dtzBeforeZeroing(int wdl) {
    return wdl == TB_WIN ? 1 : wdl == TB_CURSED_WIN ? 101 : wdl == TB_BLESSED_LOSS ? -101 : wdl == TB_LOSS ? -1 : 0;
}

/**
 * Probes the WDL result, resolving captures and en passant.
 * @param pos (const Position&) position without castling rights
 * @param wdl (int&) TB_LOSS, TB_BLESSED_LOSS, TB_DRAW, TB_CURSED_WIN or TB_WIN for the side to move
 * @return (bool) true when the tables cover the position
 */
bool probeWdl(const Position &pos, int &wdl) {
    bool zeroingBest;
    return resolveWdl(pos, wdl, zeroingBest, false);
}

/**
 * Probes the distance to the next capture or pawn move under optimal play, searching one ply when the file holds only the other side.
 * @param pos (const Position&) position without castling rights
 * @param dtz (int&) plies, positive when winning, 0 when drawn, beyond 100 in magnitude for cursed and blessed results
 * @return (bool) true when the tables cover the position
 */
bool probeDtz(const Position &pos, int &dtz) {
    int wdl;
    bool zeroingBest;
    if (!resolveWdl(pos, wdl, zeroingBest, true)) return false;
    if (wdl == TB_DRAW) { dtz = 0; return true; }
    if (zeroingBest) { dtz = dtzBeforeZeroing(wdl); return true; }
    int status = probeTable(pos, DTZ_FILE, wdl, dtz);
    if (status == PROBE_FAIL) return false;
    if (status == PROBE_OK) { dtz = (dtz + 100 * (wdl == TB_CURSED_WIN || wdl == TB_BLESSED_LOSS)) * signOf(wdl); return true; }
    MoveList moves = legalMoves(pos);
    int best = 0xFFFF;
    for (int i = 0; i < moves.size; i++) {
        Move move = moves.list[i];
        bool zeroing = pos.captured(move) >= 0 || pos.board[moveFrom(move)] % 6 == PAWN;
        Position child = pos;
        child.make(move);
        int value;
        if (zeroing) {
            int childWdl;
            if (!probeWdl(child, childWdl)) return false;
            value = dtzBeforeZeroing(-childWdl);
        } else {
            if (!probeDtz(child, value)) return false;
            value = -value;
            if (value == 1 && child.inCheck() && !legalMoves(child).size) { best = 1; continue; }
            value += signOf(value);
        }
        if (value < best && signOf(value) == signOf(wdl)) best = value;
    }
    dtz = best == 0xFFFF ? -1 : best;
    return true;
}

/**
 * Ranks a root move by its DTZ: certain wins by distance, then wins the fifty-move rule may spoil, draws, and losses mirrored.
 * @param dtz (int) DTZ after the move from the root side's view, in plies counted from the root
 * @param halfmoves (int) root fifty-move counter
 * @return (int) rank, higher is better
 */
static int rootRank(int dtz, int halfmoves) {
    if (dtz > 0) return !syzygy50MoveRule || dtz + halfmoves <= 100 ? 3000 - dtz : 1000 - std::min(dtz + halfmoves, 999);
    if (dtz < 0) return !syzygy50MoveRule || -dtz + halfmoves <= 100 ? -3000 - dtz : -1000 + std::min(-dtz + halfmoves, 999);
    return 0;
}

/**
 * Keeps the root moves that preserve the tablebase result, every move that still wins with a ply to spare under the fifty-move rule when winning; falls back to WDL when DTZ files are missing.
 * @param pos (const Position&) root position without castling rights
 * @param moves (MoveList&) receives the moves to search, the fastest first
 * @param score (int&) score to report: TB_WIN_SCORE or its negation, a small value for results the fifty-move rule spoils, or 0
 * @return (bool) true when the tables cover every root move
 */
bool probeRoot(const Position &pos, MoveList &moves, int &score) {
    MoveList legal = legalMoves(pos);
    if (!legal.size) return false;
    int ranks[256] = {};
    auto rankMoves = [&](bool useDtz) {
        for (int i = 0; i < legal.size; i++) {
            Position child = pos;
            child.make(legal.list[i]);
            int value;
            if (!useDtz || child.halfmoves == 0) {
                if (!probeWdl(child, value)) return false;
                ranks[i] = useDtz ? rootRank(dtzBeforeZeroing(-value), pos.halfmoves) : syzygy50MoveRule ? -value : -signOf(value) * 2;
                continue;
            }
            if (!probeDtz(child, value)) return false;
            value = -value;
            value += signOf(value);
            if (value == 2 && child.inCheck() && !legalMoves(child).size) value = 1;
            ranks[i] = rootRank(value, pos.halfmoves);
        }
        return true;
    };
    bool useDtz = rankMoves(true);
    if (!useDtz && !rankMoves(false)) return false;
    int bestRank = *std::max_element(ranks, ranks + legal.size), winBound = useDtz ? 2000 : 2;
    moves.size = 0;
    for (int i = 0; i < legal.size; i++)
        if (ranks[i] == bestRank) moves.add(legal.list[i]);
    for (int i = 0; i < legal.size; i++)
        if (ranks[i] != bestRank && useDtz && bestRank >= winBound && ranks[i] >= 2901 + pos.halfmoves) moves.add(legal.list[i]);
    score = bestRank >= winBound ? TB_WIN_SCORE : bestRank <= -winBound ? -TB_WIN_SCORE : signOf(bestRank);
    return true;
}
