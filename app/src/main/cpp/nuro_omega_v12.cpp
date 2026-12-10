// ============================================================================
// Nuro Omega v12 - 100% Original UCI Chess Engine (C++17)
// Zero Stockfish / Zero Ethereal code
// Optimized for Chess for Android (by Aart Bik) via OEX APK or Direct Binary
// ============================================================================
#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <chrono>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <unordered_map>

using namespace std;

enum Piece { EMPTY = 0, wP, wN, wB, wR, wQ, wK, bP, bN, bB, bR, bQ, bK };
enum Color { WHITE = 0, BLACK = 1 };

struct Move {
    uint8_t from;
    uint8_t to;
    uint8_t promo; // 0, or piece type (2=N, 3=B, 4=R, 5=Q)
    int score;
    Move(int f = 0, int t = 0, int p = 0) : from((uint8_t)f), to((uint8_t)t), promo((uint8_t)p), score(0) {}
    bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo; }
    bool isNull() const { return from == 0 && to == 0 && promo == 0; }
};

struct UndoState {
    int captured;
    int castleRights;
    int epSquare;
    int halfmoveClock;
    uint64_t zobristKey;
};

struct TTEntry {
    int depth;
    int flag; // 0 = EXACT, -1 = ALPHA (upperbound), 1 = BETA (lowerbound)
    int value;
    Move bestMove;
};

class NuroOmegaV12 {
public:
    int board[64];
    Color side;
    int castleRights; // 1:WK, 2:WQ, 4:BK, 8:BQ
    int epSquare;
    int halfmoveClock;
    uint64_t zobristKey;
    uint64_t zobristTable[13][64];
    uint64_t castleKeys[16];
    uint64_t epKeys[65];
    uint64_t sideKey;

    unordered_map<uint64_t, TTEntry> tt;
    size_t maxTTEntries = 1048576; // ~32-64 MB default
    vector<uint64_t> repHistory;
    Move killers[64][2];
    int historyHeuristic[2][64][64];

    long long nodes;
    chrono::steady_clock::time_point startTime;
    long long timeLimitMs;
    atomic<bool> stopSearch{false};

    const int mgVal[13] = {0, 95, 325, 345, 505, 960, 0, -95, -325, -345, -505, -960, 0};
    const int egVal[13] = {0, 115, 315, 340, 540, 980, 0, -115, -315, -340, -540, -980, 0};
    const int phaseWt[13] = {0, 0, 1, 1, 2, 4, 0, 0, 1, 1, 2, 4, 0};

    NuroOmegaV12() {
        uint64_t seed = 0x9E3779B97F4A7C15ULL;
        auto nextRand = [&]() {
            seed ^= seed >> 12;
            seed ^= seed << 25;
            seed ^= seed >> 27;
            return seed * 0x2545F4914F6CDD1DULL;
        };
        for (int p = 0; p < 13; ++p)
            for (int s = 0; s < 64; ++s)
                zobristTable[p][s] = nextRand();
        for (int i = 0; i < 16; ++i) castleKeys[i] = nextRand();
        for (int i = 0; i < 65; ++i) epKeys[i] = nextRand();
        sideKey = nextRand();
        tt.reserve(262144);
        setStartPos();
    }

    inline bool isWhite(int p) const { return p >= wP && p <= wK; }
    inline bool isBlack(int p) const { return p >= bP && p <= bK; }
    inline bool isOwn(int p, Color c) const { return c == WHITE ? isWhite(p) : isBlack(p); }
    inline bool isEnemy(int p, Color c) const { return c == WHITE ? isBlack(p) : isWhite(p); }
    inline int pieceType(int p) const { return p == EMPTY ? 0 : (p <= wK ? p : p - 6); }

    void computeHash() {
        zobristKey = 0;
        for (int s = 0; s < 64; ++s)
            if (board[s] != EMPTY) zobristKey ^= zobristTable[board[s]][s];
        zobristKey ^= castleKeys[castleRights & 15];
        zobristKey ^= epKeys[epSquare == -1 ? 64 : epSquare];
        if (side == BLACK) zobristKey ^= sideKey;
    }

    void setStartPos() {
        loadFEN("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    }

    void loadFEN(const string& fen) {
        memset(board, 0, sizeof(board));
        istringstream iss(fen);
        string placement, active, castling, ep;
        iss >> placement >> active >> castling >> ep >> halfmoveClock;

        int r = 7, f = 0;
        for (char c : placement) {
            if (c == '/') { r--; f = 0; }
            else if (isdigit(c)) { f += c - '0'; }
            else {
                int p = EMPTY;
                switch (c) {
                    case 'P': p = wP; break; case 'N': p = wN; break; case 'B': p = wB; break;
                    case 'R': p = wR; break; case 'Q': p = wQ; break; case 'K': p = wK; break;
                    case 'p': p = bP; break; case 'n': p = bN; break; case 'b': p = bB; break;
                    case 'r': p = bR; break; case 'q': p = bQ; break; case 'k': p = bK; break;
                }
                if (r >= 0 && r < 8 && f >= 0 && f < 8) board[r * 8 + f] = p;
                f++;
            }
        }
        side = (active == "b") ? BLACK : WHITE;
        castleRights = 0;
        for (char c : castling) {
            if (c == 'K') castleRights |= 1;
            if (c == 'Q') castleRights |= 2;
            if (c == 'k') castleRights |= 4;
            if (c == 'q') castleRights |= 8;
        }
        if (ep != "-" && ep.size() >= 2) {
            epSquare = (ep[1] - '1') * 8 + (ep[0] - 'a');
        } else {
            epSquare = -1;
        }
        repHistory.clear();
        computeHash();
        repHistory.push_back(zobristKey);
    }

    static string moveToUCI(const Move& m) {
        string s;
        s += char('a' + (m.from % 8));
        s += char('1' + (m.from / 8));
        s += char('a' + (m.to % 8));
        s += char('1' + (m.to / 8));
        if (m.promo) {
            const char pchars[] = {0, 0, 'n', 'b', 'r', 'q', 0};
            s += pchars[m.promo];
        }
        return s;
    }

    bool isSquareAttacked(int sq, Color bySide) const {
        int r = sq / 8, f = sq % 8;
        if (bySide == WHITE) {
            if (r > 0 && f > 0 && board[(r - 1) * 8 + (f - 1)] == wP) return true;
            if (r > 0 && f < 7 && board[(r - 1) * 8 + (f + 1)] == wP) return true;
        } else {
            if (r < 7 && f > 0 && board[(r + 1) * 8 + (f - 1)] == bP) return true;
            if (r < 7 && f < 7 && board[(r + 1) * 8 + (f + 1)] == bP) return true;
        }
        const int knD[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
        int targetN = (bySide == WHITE) ? wN : bN;
        for (auto& d : knD) {
            int nr = r + d[0], nf = f + d[1];
            if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 && board[nr * 8 + nf] == targetN) return true;
        }
        int targetK = (bySide == WHITE) ? wK : bK;
        for (int dr = -1; dr <= 1; ++dr) {
            for (int df = -1; df <= 1; ++df) {
                if (!dr && !df) continue;
                int nr = r + dr, nf = f + df;
                if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8 && board[nr * 8 + nf] == targetK) return true;
            }
        }
        const int ortho[4][2] = {{-1,0},{1,0},{0,-1},{0,1}};
        int tR = (bySide == WHITE) ? wR : bR, tQ = (bySide == WHITE) ? wQ : bQ;
        for (auto& d : ortho) {
            int nr = r + d[0], nf = f + d[1];
            while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                int p = board[nr * 8 + nf];
                if (p != EMPTY) { if (p == tR || p == tQ) return true; break; }
                nr += d[0]; nf += d[1];
            }
        }
        const int diag[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}};
        int tB = (bySide == WHITE) ? wB : bB;
        for (auto& d : diag) {
            int nr = r + d[0], nf = f + d[1];
            while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                int p = board[nr * 8 + nf];
                if (p != EMPTY) { if (p == tB || p == tQ) return true; break; }
                nr += d[0]; nf += d[1];
            }
        }
        return false;
    }

    int findKing(Color c) const {
        int k = (c == WHITE) ? wK : bK;
        for (int i = 0; i < 64; ++i) if (board[i] == k) return i;
        return -1;
    }

    bool inCheck(Color c) const {
        int ksq = findKing(c);
        if (ksq == -1) return false;
        return isSquareAttacked(ksq, c == WHITE ? BLACK : WHITE);
    }

    bool makeMove(const Move& m, UndoState& u) {
        u.captured = board[m.to];
        u.castleRights = castleRights;
        u.epSquare = epSquare;
        u.halfmoveClock = halfmoveClock;
        u.zobristKey = zobristKey;

        int piece = board[m.from];
        int pt = pieceType(piece);
        Color us = side;
        Color them = (us == WHITE) ? BLACK : WHITE;

        if (pt == 1 || u.captured != EMPTY) halfmoveClock = 0;
        else halfmoveClock++;

        if (pt == 1 && m.to == epSquare && u.captured == EMPTY) {
            int capSq = (us == WHITE) ? (m.to - 8) : (m.to + 8);
            u.captured = board[capSq];
            board[capSq] = EMPTY;
        }

        board[m.to] = piece;
        board[m.from] = EMPTY;

        if (m.promo) {
            board[m.to] = (us == WHITE) ? m.promo : (m.promo + 6);
        }

        if (pt == 6 && abs(int(m.to) - int(m.from)) == 2) {
            if (m.to == 6) { board[5] = wR; board[7] = EMPTY; }
            else if (m.to == 2) { board[3] = wR; board[0] = EMPTY; }
            else if (m.to == 62) { board[61] = bR; board[63] = EMPTY; }
            else if (m.to == 58) { board[59] = bR; board[56] = EMPTY; }
        }

        if (m.from == 4 || m.to == 4) castleRights &= ~3;
        if (m.from == 60 || m.to == 60) castleRights &= ~12;
        if (m.from == 0 || m.to == 0) castleRights &= ~2;
        if (m.from == 7 || m.to == 7) castleRights &= ~1;
        if (m.from == 56 || m.to == 56) castleRights &= ~8;
        if (m.from == 63 || m.to == 63) castleRights &= ~4;

        if (pt == 1 && abs(int(m.to) - int(m.from)) == 16) {
            epSquare = (int(m.from) + int(m.to)) / 2;
        } else {
            epSquare = -1;
        }

        side = them;
        computeHash();

        if (inCheck(us)) {
            unmakeMove(m, u);
            return false;
        }
        repHistory.push_back(zobristKey);
        return true;
    }

    void unmakeMove(const Move& m, const UndoState& u) {
        if (!repHistory.empty() && repHistory.back() == zobristKey) repHistory.pop_back();
        side = (side == WHITE) ? BLACK : WHITE;
        Color us = side;
        int movedPiece = board[m.to];
        if (m.promo) movedPiece = (us == WHITE) ? wP : bP;

        board[m.from] = movedPiece;
        board[m.to] = u.captured;

        if (pieceType(movedPiece) == 1 && m.to == u.epSquare) {
            board[m.to] = EMPTY;
            int capSq = (us == WHITE) ? (m.to - 8) : (m.to + 8);
            board[capSq] = u.captured;
        }

        if (pieceType(movedPiece) == 6 && abs(int(m.to) - int(m.from)) == 2) {
            if (m.to == 6) { board[7] = wR; board[5] = EMPTY; }
            else if (m.to == 2) { board[0] = wR; board[3] = EMPTY; }
            else if (m.to == 62) { board[63] = bR; board[61] = EMPTY; }
            else if (m.to == 58) { board[56] = bR; board[59] = EMPTY; }
        }

        castleRights = u.castleRights;
        epSquare = u.epSquare;
        halfmoveClock = u.halfmoveClock;
        zobristKey = u.zobristKey;
    }

    void generatePseudoMoves(vector<Move>& moves, bool capturesOnly = false) const {
        moves.clear();
        Color us = side;
        int dir = (us == WHITE) ? 8 : -8;
        int startRank = (us == WHITE) ? 1 : 6;
        int promoRank = (us == WHITE) ? 6 : 1;

        for (int sq = 0; sq < 64; ++sq) {
            int p = board[sq];
            if (!isOwn(p, us)) continue;
            int pt = pieceType(p);
            int r = sq / 8, f = sq % 8;

            if (pt == 1) {
                int fwd = sq + dir;
                if (!capturesOnly && fwd >= 0 && fwd < 64 && board[fwd] == EMPTY) {
                    if (r == promoRank) {
                        for (int pr : {5, 4, 3, 2}) moves.emplace_back(sq, fwd, pr);
                    } else {
                        moves.emplace_back(sq, fwd, 0);
                        int fwd2 = sq + 2 * dir;
                        if (r == startRank && board[fwd2] == EMPTY)
                            moves.emplace_back(sq, fwd2, 0);
                    }
                }
                for (int df : {-1, 1}) {
                    int nf = f + df;
                    if (nf < 0 || nf > 7) continue;
                    int capSq = sq + dir + df;
                    if (capSq < 0 || capSq >= 64) continue;
                    if (isEnemy(board[capSq], us) || capSq == epSquare) {
                        if (r == promoRank) {
                            for (int pr : {5, 4, 3, 2}) moves.emplace_back(sq, capSq, pr);
                        } else {
                            moves.emplace_back(sq, capSq, 0);
                        }
                    }
                }
            } else if (pt == 2) {
                const int knD[8][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
                for (auto& d : knD) {
                    int nr = r + d[0], nf = f + d[1];
                    if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                        int t = nr * 8 + nf;
                        if (board[t] == EMPTY) { if (!capturesOnly) moves.emplace_back(sq, t, 0); }
                        else if (isEnemy(board[t], us)) moves.emplace_back(sq, t, 0);
                    }
                }
            } else if (pt == 6) {
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int df = -1; df <= 1; ++df) {
                        if (!dr && !df) continue;
                        int nr = r + dr, nf = f + df;
                        if (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                            int t = nr * 8 + nf;
                            if (board[t] == EMPTY) { if (!capturesOnly) moves.emplace_back(sq, t, 0); }
                            else if (isEnemy(board[t], us)) moves.emplace_back(sq, t, 0);
                        }
                    }
                }
                if (!capturesOnly) {
                    if (us == WHITE && sq == 4) {
                        if ((castleRights & 1) && board[5] == EMPTY && board[6] == EMPTY && board[7] == wR &&
                            !isSquareAttacked(4, BLACK) && !isSquareAttacked(5, BLACK) && !isSquareAttacked(6, BLACK))
                            moves.emplace_back(4, 6, 0);
                        if ((castleRights & 2) && board[3] == EMPTY && board[2] == EMPTY && board[1] == EMPTY && board[0] == wR &&
                            !isSquareAttacked(4, BLACK) && !isSquareAttacked(3, BLACK) && !isSquareAttacked(2, BLACK))
                            moves.emplace_back(4, 2, 0);
                    } else if (us == BLACK && sq == 60) {
                        if ((castleRights & 4) && board[61] == EMPTY && board[62] == EMPTY && board[63] == bR &&
                            !isSquareAttacked(60, WHITE) && !isSquareAttacked(61, WHITE) && !isSquareAttacked(62, WHITE))
                            moves.emplace_back(60, 62, 0);
                        if ((castleRights & 8) && board[59] == EMPTY && board[58] == EMPTY && board[57] == EMPTY && board[56] == bR &&
                            !isSquareAttacked(60, WHITE) && !isSquareAttacked(59, WHITE) && !isSquareAttacked(58, WHITE))
                            moves.emplace_back(60, 58, 0);
                    }
                }
            } else {
                const int dirs[8][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{-1,1},{1,-1},{1,1}};
                int startD = (pt == 3) ? 4 : 0;
                int endD = (pt == 4) ? 4 : 8;
                for (int d = startD; d < endD; ++d) {
                    int nr = r + dirs[d][0], nf = f + dirs[d][1];
                    while (nr >= 0 && nr < 8 && nf >= 0 && nf < 8) {
                        int t = nr * 8 + nf;
                        if (board[t] == EMPTY) {
                            if (!capturesOnly) moves.emplace_back(sq, t, 0);
                        } else {
                            if (isEnemy(board[t], us)) moves.emplace_back(sq, t, 0);
                            break;
                        }
                        nr += dirs[d][0]; nf += dirs[d][1];
                    }
                }
            }
        }
    }

    bool isRepetition() const {
        if (repHistory.size() < 4) return false;
        int limit = max(0, int(repHistory.size()) - halfmoveClock - 1);
        for (int i = int(repHistory.size()) - 3; i >= limit; i -= 2) {
            if (repHistory[i] == zobristKey) return true;
        }
        return false;
    }

    int evaluate() const {
        int mgScore = 0, egScore = 0, phase = 0;
        int wBishops = 0, bBishops = 0, wKing = -1, bKing = -1;
        int wFiles[8] = {0}, bFiles[8] = {0};

        for (int sq = 0; sq < 64; ++sq) {
            int p = board[sq];
            if (p == EMPTY) continue;
            int pt = pieceType(p);
            bool w = isWhite(p);
            int r = sq / 8, f = sq % 8;
            int relR = w ? r : (7 - r);
            double cDist = abs(3.5 - f) + abs(3.5 - r);
            phase += phaseWt[pt];

            int mg = abs(mgVal[p]);
            int eg = abs(egVal[p]);

            if (pt == 1) {
                if (w) wFiles[f]++; else bFiles[f]++;
                mg += relR * 6 + int((4.0 - abs(3.5 - f)) * 4);
                eg += relR * relR * 3;
            } else if (pt == 2) {
                mg += int((7.0 - cDist) * 7) + ((relR >= 3 && relR <= 5 && f >= 2 && f <= 5) ? 12 : 0);
                eg += int((7.0 - cDist) * 5);
            } else if (pt == 3) {
                if (w) wBishops++; else bBishops++;
                mg += int((7.0 - cDist) * 5) + (relR >= 1 ? 10 : 0);
                eg += int((7.0 - cDist) * 6);
            } else if (pt == 4) {
                if (relR == 6) { mg += 24; eg += 36; }
            } else if (pt == 6) {
                if (w) wKing = sq; else bKing = sq;
                mg -= int((7.0 - cDist) * 8);
                if (relR == 0 && (f <= 2 || f >= 6)) mg += 22;
                eg += int((7.0 - cDist) * 9);
            }

            mgScore += w ? mg : -mg;
            egScore += w ? eg : -eg;
        }

        if (wBishops >= 2) { mgScore += 32; egScore += 48; }
        if (bBishops >= 2) { mgScore -= 32; egScore -= 48; }

        for (int f = 0; f < 8; ++f) {
            if (wFiles[f] > 1) { mgScore -= 14 * (wFiles[f] - 1); egScore -= 20 * (wFiles[f] - 1); }
            if (bFiles[f] > 1) { mgScore += 14 * (bFiles[f] - 1); egScore += 20 * (bFiles[f] - 1); }
        }

        if (bKing != -1) {
            int att = 0, kr = bKing / 8, kf = bKing % 8;
            for (int dr = -1; dr <= 1; ++dr)
                for (int df = -1; df <= 1; ++df)
                    if (kr + dr >= 0 && kr + dr < 8 && kf + df >= 0 && kf + df < 8)
                        if (isSquareAttacked((kr + dr) * 8 + (kf + df), WHITE)) att++;
            mgScore += att * att * 4;
        }
        if (wKing != -1) {
            int att = 0, kr = wKing / 8, kf = wKing % 8;
            for (int dr = -1; dr <= 1; ++dr)
                for (int df = -1; df <= 1; ++df)
                    if (kr + dr >= 0 && kr + dr < 8 && kf + df >= 0 && kf + df < 8)
                        if (isSquareAttacked((kr + dr) * 8 + (kf + df), BLACK)) att++;
            mgScore -= att * att * 4;
        }

        phase = min(24, phase);
        int total = (mgScore * phase + egScore * (24 - phase)) / 24;

        if (abs(total) > 400 && phase <= 8 && wKing != -1 && bKing != -1) {
            int lk = (total > 0) ? bKing : wKing;
            int wk = (total > 0) ? wKing : bKing;
            double lkCenter = abs(3.5 - (lk % 8)) + abs(3.5 - (lk / 8));
            int kDist = abs((wk % 8) - (lk % 8)) + abs((wk / 8) - (lk / 8));
            int mopup = int(lkCenter * 15 + (14 - kDist) * 6);
            total += (total > 0) ? mopup : -mopup;
        }

        total += (side == WHITE) ? 12 : -12;
        return (side == WHITE) ? total : -total;
    }

    int scoreMove(const Move& m, int ply, const Move& ttMove) const {
        if (m == ttMove) return 1000000;
        int cap = board[m.to];
        if (cap != EMPTY) {
            int v = abs(mgVal[cap]);
            int a = abs(mgVal[board[m.from]]);
            return 500000 + (v * 10 - a);
        }
        if (m.promo) return 450000 + m.promo * 100;
        if (ply < 64) {
            if (m == killers[ply][0]) return 300000;
            if (m == killers[ply][1]) return 290000;
        }
        return historyHeuristic[side][m.from][m.to];
    }

    void checkTime() {
        if ((nodes & 2047) == 0 && timeLimitMs > 0) {
            auto elapsed = chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - startTime).count();
            if (elapsed >= timeLimitMs) stopSearch.store(true, memory_order_relaxed);
        }
    }

    int quiesce(int alpha, int beta, int qdepth) {
        nodes++;
        checkTime();
        if (stopSearch.load(memory_order_relaxed)) return 0;

        int standPat = evaluate();
        if (standPat >= beta) return beta;
        if (alpha < standPat) alpha = standPat;
        if (qdepth <= 0) return alpha;

        vector<Move> caps;
        generatePseudoMoves(caps, true);
        Move dummy;
        for (auto& m : caps) m.score = scoreMove(m, 0, dummy);
        sort(caps.begin(), caps.end(), [](const Move& a, const Move& b) { return a.score > b.score; });

        UndoState u;
        for (const auto& m : caps) {
            if (!makeMove(m, u)) continue;
            int score = -quiesce(-beta, -alpha, qdepth - 1);
            unmakeMove(m, u);
            if (stopSearch.load(memory_order_relaxed)) return 0;
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
        return alpha;
    }

    int pvs(int depth, int alpha, int beta, int ply, bool allowNull) {
        nodes++;
        checkTime();
        if (stopSearch.load(memory_order_relaxed)) return 0;

        if (ply > 0 && (isRepetition() || halfmoveClock >= 100)) return 0;

        int origAlpha = alpha;
        Move ttMove;
        auto it = tt.find(zobristKey);
        if (it != tt.end()) {
            const TTEntry& e = it->second;
            ttMove = e.bestMove;
            if (e.depth >= depth && ply > 0) {
                if (e.flag == 0) return e.value;
                if (e.flag == -1 && e.value <= alpha) return e.value;
                if (e.flag == 1 && e.value >= beta) return e.value;
            }
        }

        if (depth <= 0) return quiesce(alpha, beta, 5);

        bool check = inCheck(side);
        if (check) depth++;

        if (allowNull && !check && depth >= 3 && ply > 0) {
            bool hasNonPawn = false;
            for (int s = 0; s < 64; ++s) {
                int p = board[s];
                if (isOwn(p, side) && pieceType(p) != 1 && pieceType(p) != 6) { hasNonPawn = true; break; }
            }
            if (hasNonPawn) {
                Color oldSide = side;
                int oldEp = epSquare;
                uint64_t oldHash = zobristKey;
                side = (side == WHITE) ? BLACK : WHITE;
                epSquare = -1;
                computeHash();
                int nullScore = -pvs(depth - 3, -beta, -beta + 1, ply + 1, false);
                side = oldSide;
                epSquare = oldEp;
                zobristKey = oldHash;
                if (stopSearch.load(memory_order_relaxed)) return 0;
                if (nullScore >= beta) return beta;
            }
        }

        vector<Move> moves;
        generatePseudoMoves(moves, false);
        for (auto& m : moves) m.score = scoreMove(m, ply, ttMove);
        sort(moves.begin(), moves.end(), [](const Move& a, const Move& b) { return a.score > b.score; });

        int legalCount = 0;
        int bestScore = -1000000;
        Move bestMove;
        UndoState u;

        for (size_t i = 0; i < moves.size(); ++i) {
            const Move& m = moves[i];
            bool isCap = (board[m.to] != EMPTY);
            if (!makeMove(m, u)) continue;
            legalCount++;

            int score;
            if (legalCount == 1) {
                score = -pvs(depth - 1, -beta, -alpha, ply + 1, true);
            } else {
                int reduction = (legalCount >= 5 && depth >= 3 && !isCap && !check && m.promo == 0) ? 1 : 0;
                score = -pvs(depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, true);
                if (score > alpha && reduction > 0) {
                    score = -pvs(depth - 1, -alpha - 1, -alpha, ply + 1, true);
                }
                if (score > alpha && score < beta) {
                    score = -pvs(depth - 1, -beta, -alpha, ply + 1, true);
                }
            }

            unmakeMove(m, u);
            if (stopSearch.load(memory_order_relaxed)) return 0;

            if (score > bestScore) {
                bestScore = score;
                bestMove = m;
            }
            if (score > alpha) {
                alpha = score;
                if (!isCap) historyHeuristic[side][m.from][m.to] += depth * depth;
            }
            if (alpha >= beta) {
                if (!isCap && ply < 64) {
                    if (!(killers[ply][0] == m)) {
                        killers[ply][1] = killers[ply][0];
                        killers[ply][0] = m;
                    }
                }
                break;
            }
        }

        if (legalCount == 0) {
            return check ? -(99999 - ply) : 0;
        }

        if (tt.size() >= maxTTEntries) tt.clear();
        int flag = (bestScore <= origAlpha) ? -1 : (bestScore >= beta ? 1 : 0);
        tt[zobristKey] = {depth, flag, bestScore, bestMove};
        return bestScore;
    }

    void search(int maxDepth, long long moveTimeMs) {
        nodes = 0;
        stopSearch.store(false, memory_order_relaxed);
        timeLimitMs = moveTimeMs;
        startTime = chrono::steady_clock::now();
        memset(killers, 0, sizeof(killers));

        Move bestMove;
        vector<Move> rootMoves;
        generatePseudoMoves(rootMoves, false);
        UndoState u;
        for (const auto& m : rootMoves) {
            if (makeMove(m, u)) { unmakeMove(m, u); bestMove = m; break; }
        }

        for (int d = 1; d <= maxDepth; ++d) {
            int score = pvs(d, -1000000, 1000000, 0, true);
            if (stopSearch.load(memory_order_relaxed) && d > 1) break;
            auto it = tt.find(zobristKey);
            if (it != tt.end() && !it->second.bestMove.isNull()) {
                bestMove = it->second.bestMove;
            }
            auto elapsed = max(1LL, (long long)chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - startTime).count());
            cout << "info depth " << d << " score cp " << score << " nodes " << nodes
                 << " nps " << (nodes * 1000 / elapsed) << " time " << elapsed
                 << " pv " << moveToUCI(bestMove) << "\n" << flush;
            if (abs(score) > 90000) break;
        }
        cout << "bestmove " << moveToUCI(bestMove) << "\n" << flush;
    }

    void applyUCIMove(const string& uciStr) {
        vector<Move> moves;
        generatePseudoMoves(moves, false);
        UndoState u;
        for (const auto& m : moves) {
            if (moveToUCI(m) == uciStr) {
                makeMove(m, u);
                return;
            }
        }
    }
};

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    NuroOmegaV12 engine;
    mutex mtx;
    condition_variable cv;
    queue<string> cmdQueue;
    bool quitFlag = false;
    bool searching = false;

    // Background search worker so "stop" & "quit" work instantly in Chess for Android
    thread worker([&]() {
        while (true) {
            string line;
            {
                unique_lock<mutex> lk(mtx);
                cv.wait(lk, [&]() { return !cmdQueue.empty() || quitFlag; });
                if (quitFlag && cmdQueue.empty()) break;
                line = move(cmdQueue.front());
                cmdQueue.pop();
                searching = true;
            }

            istringstream iss(line);
            string token;
            iss >> token;
            if (token == "ucinewgame") {
                engine.tt.clear();
                memset(engine.historyHeuristic, 0, sizeof(engine.historyHeuristic));
                engine.setStartPos();
            } else if (token == "position") {
                string sub;
                iss >> sub;
                if (sub == "startpos") {
                    engine.setStartPos();
                    iss >> sub;
                } else if (sub == "fen") {
                    string fen, part;
                    while (iss >> part && part != "moves") {
                        if (!fen.empty()) fen += " ";
                        fen += part;
                    }
                    engine.loadFEN(fen);
                    sub = part;
                }
                if (sub == "moves") {
                    string mv;
                    while (iss >> mv) engine.applyUCIMove(mv);
                }
            } else if (token == "go") {
                int maxDepth = 64;
                long long movetime = 1500;
                long long wtime = -1, btime = -1, winc = 0, binc = 0;
                bool infinite = false;
                string param;
                while (iss >> param) {
                    if (param == "depth") { iss >> maxDepth; movetime = 0; }
                    else if (param == "movetime") { iss >> movetime; }
                    else if (param == "wtime") { iss >> wtime; }
                    else if (param == "btime") { iss >> btime; }
                    else if (param == "winc") { iss >> winc; }
                    else if (param == "binc") { iss >> binc; }
                    else if (param == "infinite") { infinite = true; movetime = 0; }
                }
                if (!infinite && (wtime >= 0 || btime >= 0)) {
                    long long rem = (engine.side == WHITE) ? wtime : btime;
                    long long inc = (engine.side == WHITE) ? winc : binc;
                    movetime = max(50LL, rem / 25 + inc / 2);
                }
                engine.search(maxDepth, movetime);
            }

            {
                lock_guard<mutex> lk(mtx);
                searching = false;
            }
        }
    });

    string line, token;
    while (getline(cin, line)) {
        istringstream iss(line);
        token.clear();
        iss >> token;
        if (token.empty()) continue;

        if (token == "uci") {
            cout << "id name Nuro Omega v12 (Original)\n";
            cout << "id author Sabrina Chowdhury Tithi\n";
            cout << "option name Hash type spin default 64 min 1 max 1024\n";
            cout << "option name Threads type spin default 1 min 1 max 64\n";
            cout << "uciok\n" << flush;
        } else if (token == "isready") {
            cout << "readyok\n" << flush;
        } else if (token == "setoption") {
            string word, name, val;
            while (iss >> word) {
                if (word == "name") { iss >> name; }
                else if (word == "value") { iss >> val; }
            }
            if (name == "Hash" && !val.empty()) {
                long long mb = max(1LL, min(1024LL, stoll(val)));
                lock_guard<mutex> lk(mtx);
                if (!searching) {
                    engine.maxTTEntries = size_t(mb) * 16384ULL;
                    engine.tt.clear();
                }
            }
        } else if (token == "stop") {
            engine.stopSearch.store(true, memory_order_relaxed);
        } else if (token == "quit") {
            engine.stopSearch.store(true, memory_order_relaxed);
            {
                lock_guard<mutex> lk(mtx);
                quitFlag = true;
            }
            cv.notify_one();
            break;
        } else if (token == "ucinewgame" || token == "position" || token == "go") {
            {
                lock_guard<mutex> lk(mtx);
                cmdQueue.push(line);
            }
            cv.notify_one();
        }
    }

    if (worker.joinable()) worker.join();
    return 0;
}
