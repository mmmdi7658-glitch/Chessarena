#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ca {

constexpr const char* START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

enum Piece : int8_t { EMPTY=0, PAWN=1, KNIGHT=2, BISHOP=3, ROOK=4, QUEEN=5, KING=6 };
enum MoveFlag : uint8_t { NORMAL=0, EN_PASSANT=1, CASTLING=2 };

struct Move {
    uint8_t from=0, to=0;
    uint8_t promotion=0; // 0, N, B, R, Q (Piece values)
    uint8_t flags=0;
    bool operator==(const Move& o) const { return from==o.from && to==o.to && promotion==o.promotion && flags==o.flags; }
};

struct Position {
    std::array<int8_t,128> board{};
    int8_t side=1; // +1 white, -1 black
    uint8_t castling=0; // KQkq = 1,2,4,8
    int16_t ep=-1;
    uint16_t halfmove=0;
    uint16_t fullmove=1;
};

bool parseFen(const std::string& fen, Position& out, std::string* error=nullptr);
std::string toFen(const Position& p);
bool squareAttacked(const Position& p, int sq, int bySide);
bool inCheck(const Position& p, int side);
std::vector<Move> legalMoves(const Position& p);
Position applyMove(const Position& p, const Move& m);
bool parseUci(const std::string& text, const Position& p, Move& out);
std::string toUci(const Move& m);
std::string san(const Position& p, const Move& m);
uint64_t perft(const Position& p, int depth);
bool insufficientMaterial(const Position& p);
bool isDrawBy50Move(const Position& p); // claimable at 100 half-moves
bool isDrawBy75Move(const Position& p); // automatic at 150 half-moves
std::string gameStatus(const Position& p); // playing/check/checkmate/stalemate/draw

int squareFromName(const std::string& s);
std::string squareName(int sq);
int actionIndex(const Move& m); // from*64+to; promotion is a separate policy head

} // namespace ca
