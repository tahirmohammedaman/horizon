// The tablebase we didn't build into the engines (D52): a showcase-only tool.
//
// Solves K+R vs K and K+Q vs K perfectly, then grades how far the engines'
// moves are from perfect play. Nothing here is linked into the engine, datagen
// or training; it links *against* horizon_core, and only behind
// -DHORIZON_SHOWCASE=ON:
//
//   HORIZON_BUILD_DIR=showcase scripts/build.sh Release -DHORIZON_SHOWCASE=ON
//   -DHORIZON_TESTS=OFF
//
// There is no second implementation of the rules. Every node of the game graph
// is a FEN handed to Position, and every edge comes from generate<LEGAL> and
// do_move. Retrograde analysis then runs on that graph, inverted: start from
// the checkmates and walk backwards a ply at a time. A strong-side node is won
// as soon as one child is; a weak-side node is lost once all its children are.
// Whatever is still unsolved when the walk stops is a draw.
//
//   solve [--watch MS]         build both tables into data/tablebase/, print them
//   verify                     re-derive every value from its children, forwards
//   krkopt FILE                compare with the 1994 UCI KRK database, row by row
//   probe FEN                  value of a position and of each legal move
//   line FEN                   one perfect line, as UCI moves
//   sample N SEED OUT_PREFIX   random won starts, plus the hardest ones
//   grade FILE                 grade games: id <tab> fen <tab> uci moves
//   evalmap LABEL [NET]        static eval against the truth, all won positions
//   show TITLE FEN MOVES [--ms N] [--claims "N N - ..."]
//                              replay a line with the distance to mate on screen

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "horizon/bitboard.h"
#include "horizon/eval.h"
#include "horizon/movegen.h"
#include "horizon/nnue.h"
#include "horizon/notation.h"
#include "horizon/position.h"

using namespace horizon;

namespace {

// Plies to mate with best play by both sides, or one of these.
constexpr std::uint8_t DRAW = 254;
constexpr std::uint8_t ILLEGAL = 255;

// The strong side is White in the table. A position with the strong side as
// Black is looked up mirrored top to bottom, which is exact without pawns.
constexpr int NODES = 2 * 64 * 64 * 64;
constexpr const char* DIR = "data/tablebase/";

int node_of(Color stm, int wk, int bk, int piece) {
    return (int(stm) << 18) | (wk << 12) | (bk << 6) | piece;
}
Color node_stm(int n) { return Color(n >> 18); }
int node_wk(int n) { return (n >> 12) & 63; }
int node_bk(int n) { return (n >> 6) & 63; }
int node_piece(int n) { return n & 63; }

std::string fen_of(char letter, int node) {
    char board[64];
    std::fill_n(board, 64, ' ');
    board[node_wk(node)] = 'K';
    board[node_bk(node)] = 'k';
    board[node_piece(node)] = letter;
    std::string s;
    for (int r = 7; r >= 0; --r) {
        int gap = 0;
        for (int f = 0; f < 8; ++f) {
            const char c = board[r * 8 + f];
            if (c == ' ') {
                ++gap;
                continue;
            }
            if (gap) s += char('0' + gap);
            gap = 0;
            s += c;
        }
        if (gap) s += char('0' + gap);
        if (r) s += '/';
    }
    return s + (node_stm(node) == WHITE ? " w - - 0 1" : " b - - 0 1");
}

struct Table {
    const char* name;
    PieceType type;
    char letter;
    std::vector<std::uint8_t> plies;

    std::string path() const { return std::string(DIR) + name + ".bin"; }
};

Table g_krk{"KRK", ROOK, 'R', {}};
Table g_kqk{"KQK", QUEEN, 'Q', {}};

// A node's children as graph edges. `moves` also counts captures of the piece,
// which lead to bare kings: they have no child node, so a weak-side node with
// one never reaches zero remaining moves, which is what makes it a draw.
struct Graph {
    std::vector<int> first;  // NODES + 1 offsets into child
    std::vector<int> child;
    std::vector<std::uint8_t> moves;
    std::vector<std::uint8_t> checked;
};

// The game graph, entirely from the engine. Returns it and marks illegal nodes.
Graph build_graph(Table& t) {
    Graph g;
    g.first.assign(NODES + 1, 0);
    g.moves.assign(NODES, 0);
    g.checked.assign(NODES, 0);
    t.plies.assign(NODES, ILLEGAL);
    std::vector<int> child;
    child.reserve(NODES * 8);

    for (int n = 0; n < NODES; ++n) {
        g.first[n] = int(child.size());
        const int a = node_wk(n), b = node_bk(n), c = node_piece(n);
        if (a == b || a == c || b == c) continue;
        // Legality is the engine's call too: the FEN parser refuses a position
        // where the side not to move is in check, adjacent kings included.
        Position pos;
        try {
            pos.set(fen_of(t.letter, n));
        } catch (const std::invalid_argument&) {
            continue;
        }
        t.plies[n] = DRAW;
        g.checked[n] = pos.checkers() != 0;
        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            const Move m = em.move;
            ++g.moves[n];
            pos.do_move(m);
            if (pos.count<ROOK>() + pos.count<QUEEN>() > 0)
                child.push_back(node_of(pos.side_to_move(), pos.square<KING>(WHITE),
                                        pos.square<KING>(BLACK),
                                        lsb(pos.pieces(WHITE, t.type))));
            pos.undo_move(m);
        }
    }
    g.first[NODES] = int(child.size());
    g.child = std::move(child);
    return g;
}

// ---------------------------------------------------------------------------
// The live picture, for the clip: real solver state, one frame per ply.
// ---------------------------------------------------------------------------
void paint_solve(const Table& t, int ply, long solved, long total, int ms) {
    long weak[64] = {}, weak_done[64] = {};
    long by_moves[32] = {};
    for (int n = 0; n < NODES; ++n) {
        const auto v = t.plies[n];
        if (v == ILLEGAL) continue;
        if (node_stm(n) == BLACK) {
            ++weak[node_bk(n)];
            if (v != DRAW) ++weak_done[node_bk(n)];
        }
        if (v != DRAW) ++by_moves[(v + 1) / 2];
    }
    long peak = 1;
    for (long x : by_moves) peak = std::max(peak, x);

    std::ostringstream o;
    o << "\033[H\033[1m " << (t.type == ROOK ? "KING AND ROOK" : "KING AND QUEEN")
      << " AGAINST A LONE KING\033[0m\033[K\n"
      << " Solving backwards from checkmate, one ply at a time. Every position, "
         "every legal move.\033[K\n\033[K\n";
    o << "  lone king's square: how much of it is solved"
      << "                   positions by moves to mate\033[K\n\033[K\n";
    const auto bar = [&](int depth) {
        if (t.type != ROOK && depth > 10) return;
        char label[32];
        std::snprintf(label, sizeof label, "%2d ", depth);
        o << label;
        const int width = int(44 * double(by_moves[depth]) / double(peak));
        o << "\033[38;2;255;186;40m" << std::string(size_t(width), '#') << "\033[0m ";
        if (by_moves[depth]) o << by_moves[depth];
    };
    const char* ranks = "12345678";
    int row = 0;
    for (int r = 7; r >= 0; --r) {
        for (int line = 0; line < 2; ++line, ++row) {
            o << "  " << (line == 0 ? ranks[r] : ' ') << " ";
            for (int f = 0; f < 8; ++f) {
                const int s = r * 8 + f;
                const double share = weak[s] ? double(weak_done[s]) / double(weak[s]) : 0;
                const int red = int(30 + 225 * share), green = int(36 + 150 * share),
                          blue = int(48 - 8 * share);
                char cell[64];
                std::snprintf(cell, sizeof cell, "\033[48;2;%d;%d;%dm      \033[0m", red, green,
                              blue);
                o << cell;
            }
            o << "      ";
            bar(row);
            o << "\033[K\n";
        }
    }
    o << "     a     b     c     d     e     f     g     h            ";
    bar(16);
    o << "\033[K\n\033[K\n";
    o << "\033[1m  ply " << ply << "\033[0m    solved " << solved << " of " << total
      << " legal positions (" << int(100.0 * double(solved) / double(total)) << "%)\033[K\n"
      << "  paced at " << ms
      << " ms a ply for the camera; the sums are the real solver's\033[K\n";
    std::cout << o.str() << std::flush;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

void solve(Table& t, int watch_ms) {
    Graph g = build_graph(t);

    // Invert the edges: a node's parents are what the walk needs.
    std::vector<int> pfirst(NODES + 1, 0);
    for (int c : g.child) ++pfirst[c + 1];
    std::partial_sum(pfirst.begin(), pfirst.end(), pfirst.begin());
    std::vector<int> parent(g.child.size());
    std::vector<int> fill(pfirst.begin(), pfirst.end() - 1);
    for (int n = 0; n < NODES; ++n)
        for (int e = g.first[n]; e < g.first[n + 1]; ++e)
            parent[size_t(fill[g.child[e]]++)] = n;

    std::vector<std::uint8_t> left = g.moves;
    std::vector<int> frontier, next;
    long total = 0;
    for (int n = 0; n < NODES; ++n) {
        if (t.plies[n] == ILLEGAL) continue;
        ++total;
        if (g.moves[n] == 0 && g.checked[n]) {
            t.plies[n] = 0;
            frontier.push_back(n);
        }
    }

    long solved = long(frontier.size());
    if (watch_ms) {
        std::cout << "\033[2J";
        paint_solve(t, 0, solved, total, watch_ms);
    }
    for (int ply = 0; !frontier.empty(); ++ply) {
        next.clear();
        for (int n : frontier) {
            for (int e = pfirst[n]; e < pfirst[n + 1]; ++e) {
                const int p = parent[size_t(e)];
                if (t.plies[p] != DRAW) continue;
                if (node_stm(p) == WHITE || --left[p] == 0) {
                    t.plies[p] = std::uint8_t(ply + 1);
                    next.push_back(p);
                }
            }
        }
        solved += long(next.size());
        frontier.swap(next);
        if (watch_ms && !frontier.empty()) paint_solve(t, ply + 1, solved, total, watch_ms);
    }
    if (watch_ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(watch_ms * 6));
        std::cout << "\033[2J\033[H";
    }
}

void report(const Table& t) {
    long side[2][40] = {}, draws[2] = {}, legal[2] = {};
    int longest = 0;
    for (int n = 0; n < NODES; ++n) {
        const auto v = t.plies[n];
        if (v == ILLEGAL) continue;
        const int c = int(node_stm(n));
        ++legal[c];
        if (v == DRAW) {
            ++draws[c];
            continue;
        }
        ++side[c][(v + 1) / 2];
        longest = std::max(longest, int(v));
    }
    std::cout << t.name << ": legal strong-to-move " << legal[WHITE] << ", weak-to-move "
              << legal[BLACK] << "; drawn " << draws[WHITE] << " / " << draws[BLACK]
              << "; longest mate " << (longest + 1) / 2 << " moves (" << longest << " plies)\n"
              << "moves  strong-to-move  weak-to-move\n";
    for (int d = 0; d <= (longest + 1) / 2; ++d)
        std::cout << d << "\t" << side[WHITE][d] << "\t" << side[BLACK][d] << "\n";
}

void save(const Table& t) {
    std::ofstream f(t.path(), std::ios::binary);
    f.write(reinterpret_cast<const char*>(t.plies.data()), NODES);
    if (!f) throw std::runtime_error("cannot write " + t.path());
}

void load(Table& t) {
    t.plies.resize(NODES);
    std::ifstream f(t.path(), std::ios::binary);
    f.read(reinterpret_cast<char*>(t.plies.data()), NODES);
    if (!f) throw std::runtime_error("cannot read " + t.path() + " (run `solve` first)");
}

// ---------------------------------------------------------------------------
// Lookups on a real position
// ---------------------------------------------------------------------------
Table* table_for(const Position& pos, Color& strong) {
    if (popcount(pos.pieces()) != 3) return nullptr;
    for (Color c : {WHITE, BLACK}) {
        if (pos.count<ROOK>(c) == 1) {
            strong = c;
            return &g_krk;
        }
        if (pos.count<QUEEN>(c) == 1) {
            strong = c;
            return &g_kqk;
        }
    }
    return nullptr;
}

// DRAW for a position off the tables' map, which only ever means the piece has
// just been taken: bare kings.
std::uint8_t lookup(const Position& pos, Table& t, Color strong) {
    if (popcount(pos.pieces()) != 3) return DRAW;
    const auto sq = [&](Square s) { return int(strong == WHITE ? s : flip_rank(s)); };
    const Color stm = strong == WHITE ? pos.side_to_move() : ~pos.side_to_move();
    return t
        .plies[size_t(node_of(stm, sq(pos.square<KING>(strong)), sq(pos.square<KING>(~strong)),
                              sq(lsb(pos.pieces(strong, t.type)))))];
}

int to_moves(int plies) { return (plies + 1) / 2; }

// ---------------------------------------------------------------------------
// verify: the proof check. Solve() walked backwards; this walks forwards over
// every node, through the engine, and needs no state from the walk.
// ---------------------------------------------------------------------------
long verify(Table& t) {
    long bad = 0, checked = 0;
    for (int n = 0; n < NODES; ++n) {
        const auto v = t.plies[n];
        if (v == ILLEGAL) continue;
        ++checked;
        Position pos(fen_of(t.letter, n));
        const bool strong_moves = pos.side_to_move() == WHITE;
        const MoveList<LEGAL> list(pos);
        int best = strong_moves ? 1000 : -1;  // child plies
        bool child_draw = false;
        for (const ExtMove& em : list) {
            pos.do_move(em.move);
            const auto c = lookup(pos, t, WHITE);
            pos.undo_move(em.move);
            if (c == ILLEGAL) {
                ++bad;
                continue;
            }
            if (c == DRAW) {
                child_draw = true;
                continue;
            }
            best = strong_moves ? std::min(best, int(c)) : std::max(best, int(c));
        }
        int expect;
        if (list.size() == 0)
            expect = pos.checkers() ? 0 : DRAW;
        else if (strong_moves)
            expect = best == 1000 ? DRAW : best + 1;
        else
            expect = child_draw ? DRAW : best + 1;
        bad += expect != v;
    }
    std::cout << t.name << ": verified " << checked
              << " positions forwards through the engine, " << bad << " wrong\n";
    return bad;
}

// ---------------------------------------------------------------------------
// krkopt: the 1994 database, Black to move, White king in a1-d1-d4.
// ---------------------------------------------------------------------------
int krkopt(const std::string& path) {
    static const std::map<std::string, int> words = {
        {"zero", 0},     {"one", 1},     {"two", 2},     {"three", 3},     {"four", 4},
        {"five", 5},     {"six", 6},     {"seven", 7},   {"eight", 8},     {"nine", 9},
        {"ten", 10},     {"eleven", 11}, {"twelve", 12}, {"thirteen", 13}, {"fourteen", 14},
        {"fifteen", 15}, {"sixteen", 16}};
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot read " + path);
    std::string line;
    long rows = 0, same = 0, differ = 0, off_table = 0;
    while (std::getline(f, line)) {
        if (line.empty() || line == "\r") continue;
        if (line.back() == '\r') line.pop_back();
        std::vector<std::string> cols;
        std::stringstream ss(line);
        for (std::string c; std::getline(ss, c, ',');) cols.push_back(c);
        if (cols.size() != 7) throw std::runtime_error("bad row: " + line);
        const auto sq = [&](int i) {
            return (cols[size_t(i + 1)][0] - '1') * 8 + (cols[size_t(i)][0] - 'a');
        };
        const int n = node_of(BLACK, sq(0), sq(4), sq(2));
        const auto v = g_krk.plies[size_t(n)];
        ++rows;
        if (v == ILLEGAL) {
            ++off_table;
            if (off_table <= 5) std::cout << "illegal here: " << line << "\n";
            continue;
        }
        const bool match =
            cols[6] == "draw" ? v == DRAW : (v != DRAW && v / 2 == words.at(cols[6]));
        if (match) {
            ++same;
        } else {
            ++differ;
            if (differ <= 10)
                std::cout << "differs: " << line << " here "
                          << (v == DRAW ? std::string("draw") : std::to_string(v / 2)) << "\n";
        }
    }
    std::cout << "krkopt: " << rows << " rows, " << same << " agree, " << differ << " differ, "
              << off_table << " illegal here\n";
    return differ + off_table ? 1 : 0;
}

// ---------------------------------------------------------------------------
// probe, line
// ---------------------------------------------------------------------------
std::string value_text(int v) {
    if (v == DRAW) return "draw";
    if (v == ILLEGAL) return "illegal";
    return "mate in " + std::to_string(to_moves(v)) + " (" + std::to_string(v) + " plies)";
}

int probe(const std::string& fen) {
    Position pos(fen);
    Color strong = WHITE;
    Table* t = table_for(pos, strong);
    if (!t) throw std::runtime_error("not KRK or KQK");
    std::cout << t->name << " " << value_text(lookup(pos, *t, strong)) << "\n";
    for (const ExtMove& em : MoveList<LEGAL>(pos)) {
        std::string san = move_to_san(pos, em.move);
        pos.do_move(em.move);
        std::cout << "  " << san << "\t" << value_text(lookup(pos, *t, strong)) << "\n";
        pos.undo_move(em.move);
    }
    return 0;
}

// The children of a won node: the fastest mate for the strong side, the longest
// defence for the weak one. The first such move in generator order.
std::vector<std::string> perfect_line(Position& pos, Table& t, Color strong) {
    std::vector<std::string> out;
    while (true) {
        const auto v = lookup(pos, t, strong);
        if (v == DRAW || v == 0) return out;
        const bool strong_moves = pos.side_to_move() == strong;
        Move pick = Move::none();
        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            pos.do_move(em.move);
            const auto c = lookup(pos, t, strong);
            pos.undo_move(em.move);
            if (c == v - 1) {
                pick = em.move;
                if (strong_moves) break;
            }
        }
        out.push_back(move_to_uci(pick));
        pos.do_move(pick);
    }
}

// ---------------------------------------------------------------------------
// sample: starts in the format of raw/g10-datagen-shuffle-starts.txt
// ---------------------------------------------------------------------------
void sample(int count, unsigned seed, const std::string& prefix) {
    for (Table* t : {&g_krk, &g_kqk}) {
        std::vector<int> won;
        std::vector<int> hardest;
        int longest = 0;
        for (int n = 0; n < NODES; ++n)
            if (node_stm(n) == WHITE && t->plies[n] != DRAW && t->plies[n] != ILLEGAL)
                longest = std::max(longest, int(t->plies[n]));
        for (int n = 0; n < NODES; ++n) {
            if (node_stm(n) != WHITE || t->plies[n] == DRAW || t->plies[n] == ILLEGAL) continue;
            won.push_back(n);
            if (t->plies[n] == longest) hardest.push_back(n);
        }
        std::mt19937 rng(seed);
        std::shuffle(won.begin(), won.end(), rng);
        std::shuffle(hardest.begin(), hardest.end(), rng);
        const std::string sig = std::string(t->type == ROOK ? "KRvK" : "KQvK");
        const auto write = [&](const char* set, const std::vector<int>& from, int k) {
            std::ofstream f(prefix + "-" + set + "-" + t->name + ".txt");
            int id = 0;
            for (int n : from) {
                if (id == k) break;
                std::string fen = fen_of(t->letter, n);
                f << set << ++id << "|" << set << "|9|" << sig << "|0|" << fen << "\n";
            }
        };
        write("uniform", won, count);
        write("hardest", hardest, count / 4);
        std::cout << t->name << ": " << won.size() << " won strong-to-move, " << hardest.size()
                  << " at the longest mate (" << to_moves(longest) << " moves)\n";
    }
}

// ---------------------------------------------------------------------------
// grade
// ---------------------------------------------------------------------------
struct Grade {
    std::string status = "none";  // none | entry-draw | mate | open | thrown
    std::string name = "-";
    char strong = '-';
    int entry_ply = -1, start_moves = -1, attacker_moves = 0, perfect = 0, slower = 0,
        wasted = 0, gifted = 0, worst = 0, left_moves = -1, thrown_ply = -1;
    double chance = 0;  // sum over attacker moves of (perfect moves / legal moves)
};

Grade grade_game(const std::string& fen, const std::vector<std::string>& moves) {
    Grade g;
    Position pos(fen);
    Table* t = nullptr;
    Color strong = WHITE;
    for (std::size_t i = 0;; ++i) {
        if (!t) {
            t = table_for(pos, strong);
            if (t) {
                g.name = t->name;
                g.strong = strong == WHITE ? 'w' : 'b';
                g.entry_ply = int(i);
                const auto v = lookup(pos, *t, strong);
                if (v == DRAW) {
                    g.status = "entry-draw";
                    return g;
                }
                g.start_moves = to_moves(v);
                g.status = "open";
            }
        }
        if (t) {
            const int v = lookup(pos, *t, strong);
            g.left_moves = to_moves(v);
            if (v == 0) {
                g.status = "mate";
                break;
            }
        }
        if (i == moves.size()) break;
        const Move m = uci_to_move(pos, moves[i]);
        if (m == Move::none()) throw std::runtime_error("illegal move " + moves[i]);
        if (!t) {
            pos.do_move(m);
            continue;
        }
        const int v = lookup(pos, *t, strong);
        if (pos.side_to_move() == strong) {
            int legal = 0, best = 0;
            for (const ExtMove& em : MoveList<LEGAL>(pos)) {
                pos.do_move(em.move);
                const int c = lookup(pos, *t, strong);
                pos.undo_move(em.move);
                ++legal;
                best += c == v - 1;
            }
            g.chance += double(best) / legal;
            ++g.attacker_moves;
            pos.do_move(m);
            const int c = lookup(pos, *t, strong);
            if (c == DRAW) {
                g.status = "thrown";
                g.thrown_ply = int(i);
                break;
            }
            const int extra = (c + 1 - v) / 2;
            g.wasted += extra;
            g.worst = std::max(g.worst, extra);
            ++(extra ? g.slower : g.perfect);
        } else {
            pos.do_move(m);
            const int c = lookup(pos, *t, strong);
            if (c == DRAW) throw std::runtime_error("a won node has a drawn child: " + fen);
            g.gifted += (v - (c + 1)) / 2;
        }
    }
    // The identity the whole grading rests on: every move of a mated game is
    // either on the perfect path or accounted for here.
    if (g.status == "mate" && g.start_moves + g.wasted - g.gifted != g.attacker_moves)
        throw std::runtime_error("the books don't balance: " + fen);
    return g;
}

int grade(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot read " + path);
    std::cout
        << "id\ttable\tstrong\tstatus\tentry_ply\tstart_moves\tattacker_moves\tperfect\tslower"
           "\twasted\tgifted\tworst\tleft_moves\tthrown_ply\tchance\n";
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string id, fen, list;
        std::getline(ss, id, '\t');
        std::getline(ss, fen, '\t');
        std::getline(ss, list, '\t');
        std::vector<std::string> moves;
        std::stringstream ms(list);
        for (std::string m; ms >> m;) moves.push_back(m);
        const Grade g = grade_game(fen, moves);
        std::cout << id << '\t' << g.name << '\t' << g.strong << '\t' << g.status << '\t'
                  << g.entry_ply << '\t' << g.start_moves << '\t' << g.attacker_moves << '\t'
                  << g.perfect << '\t' << g.slower << '\t' << g.wasted << '\t' << g.gifted
                  << '\t' << g.worst << '\t' << g.left_moves << '\t' << g.thrown_ply << '\t'
                  << g.chance << '\n';
    }
    return 0;
}

// ---------------------------------------------------------------------------
// evalmap: what the evaluation alone knows, with no search at all.
// ---------------------------------------------------------------------------
std::vector<double> ranks_of(const std::vector<double>& x) {
    std::vector<int> order(x.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(),
              [&](int a, int b) { return x[size_t(a)] < x[size_t(b)]; });
    std::vector<double> r(x.size());
    for (std::size_t i = 0; i < order.size();) {
        std::size_t j = i;
        while (j < order.size() && x[size_t(order[j])] == x[size_t(order[i])]) ++j;
        for (std::size_t k = i; k < j; ++k) r[size_t(order[k])] = double(i + j - 1) / 2;
        i = j;
    }
    return r;
}

double spearman(const std::vector<double>& a, const std::vector<double>& b) {
    const auto ra = ranks_of(a), rb = ranks_of(b);
    const double n = double(ra.size());
    const double ma = std::accumulate(ra.begin(), ra.end(), 0.0) / n;
    const double mb = std::accumulate(rb.begin(), rb.end(), 0.0) / n;
    double ab = 0, aa = 0, bb = 0;
    for (std::size_t i = 0; i < ra.size(); ++i) {
        ab += (ra[i] - ma) * (rb[i] - mb);
        aa += (ra[i] - ma) * (ra[i] - ma);
        bb += (rb[i] - mb) * (rb[i] - mb);
    }
    return ab / std::sqrt(aa * bb);
}

template <typename Eval>
void evalmap_table(const std::string& label, Table& t, Eval& eval) {
    std::vector<double> dtm, score;
    long by[40] = {};
    double sum[40] = {};
    long picks = 0, perfect = 0, thrown = 0;
    double wasted = 0;
    for (int n = 0; n < NODES; ++n) {
        const auto v = t.plies[n];
        if (node_stm(n) != WHITE || v == DRAW || v == ILLEGAL) continue;
        Position pos(fen_of(t.letter, n));
        if (pos.checkers()) continue;
        eval.reset(pos);
        const double s = eval.evaluate(pos);
        dtm.push_back(to_moves(v));
        score.push_back(s);
        by[to_moves(v)]++;
        sum[to_moves(v)] += s;

        // The move a pure static evaluation would pick: search depth one, no
        // mate detection, nothing but the number.
        Move best = Move::none();
        double top = -1e9;
        int child = 0;
        for (const ExtMove& em : MoveList<LEGAL>(pos)) {
            pos.do_move(em.move);
            eval.reset(pos);
            const double e = -double(eval.evaluate(pos));
            const int c = lookup(pos, t, WHITE);
            pos.undo_move(em.move);
            if (e > top) {
                top = e;
                best = em.move;
                child = c;
            }
        }
        ++picks;
        if (child == DRAW) {
            ++thrown;
        } else {
            perfect += child == v - 1;
            wasted += double(child + 1 - v) / 2;
        }
    }
    char line[256];
    std::snprintf(
        line, sizeof line,
        "%s %s: %zu won quiet positions; Spearman(eval, moves to mate) %+.3f; one-ply "
        "pick perfect %.1f%%, throws the win %.1f%%, wastes %.2f moves a move\n",
        label.c_str(), t.name, dtm.size(), spearman(score, dtm),
        100.0 * double(perfect) / double(picks), 100.0 * double(thrown) / double(picks),
        wasted / double(picks - thrown));
    std::cout << line << "  moves to mate: mean eval cp\n";
    for (int d = 1; d < 40; ++d)
        if (by[d]) std::cout << "  " << d << "\t" << long(sum[d] / double(by[d])) << "\n";
}

// The yardstick for the one-ply numbers: a uniformly random legal move.
void randommap(Table& t) {
    long nodes = 0;
    double perfect = 0, thrown = 0, wasted = 0, kept = 0;
    for (int n = 0; n < NODES; ++n) {
        const auto v = t.plies[n];
        if (node_stm(n) != WHITE || v == DRAW || v == ILLEGAL) continue;
        Position pos(fen_of(t.letter, n));
        const MoveList<LEGAL> list(pos);
        const double share = 1.0 / double(list.size());
        for (const ExtMove& em : list) {
            pos.do_move(em.move);
            const int c = lookup(pos, t, WHITE);
            pos.undo_move(em.move);
            if (c == DRAW) {
                thrown += share;
                continue;
            }
            kept += share;
            perfect += share * (c == v - 1);
            wasted += share * double(c + 1 - v) / 2;
        }
        ++nodes;
    }
    char line[256];
    std::snprintf(
        line, sizeof line,
        "random %s: %ld won positions; a random move is perfect %.1f%%, throws the win "
        "%.1f%%, wastes %.2f moves a move\n",
        t.name, nodes, 100 * perfect / double(nodes), 100 * thrown / double(nodes),
        wasted / kept);
    std::cout << line;
}

int evalmap(const std::string& label, const std::string& net) {
    if (label == "random") {
        randommap(g_krk);
        randommap(g_kqk);
        return 0;
    }
    if (net.empty()) {
        ClassicEval e;
        evalmap_table(label, g_krk, e);
        evalmap_table(label, g_kqk, e);
        return 0;
    }
    std::string error;
    if (!nnue::load(net, error)) throw std::runtime_error(error);
    nnue::NnueEval e;
    evalmap_table(label, g_krk, e);
    evalmap_table(label, g_kqk, e);
    return 0;
}

// ---------------------------------------------------------------------------
// show: a line on a board, the true distance beside it, for the clips.
// ---------------------------------------------------------------------------
void paint_board(const Position& pos, const std::string& title, const std::string& side) {
    std::ostringstream o;
    o << "\033[H\033[1m " << title << "\033[0m\033[K\n\033[K\n";
    std::vector<std::string> notes;
    std::stringstream ss(side);
    for (std::string l; std::getline(ss, l);) notes.push_back(l);
    int row = 0;
    for (int r = 7; r >= 0; --r) {
        for (int line = 0; line < 3; ++line, ++row) {
            o << "   ";
            for (int f = 0; f < 8; ++f) {
                const Square s = make_square(File(f), Rank(r));
                const bool light = (f + r) % 2;
                o << (light ? "\033[48;2;181;136;99m" : "\033[48;2;122;84;58m");
                const Piece p = pos.piece_on(s);
                if (line == 1 && p != NO_PIECE) {
                    const char* glyph = type_of(p) == KING   ? "♚"
                                        : type_of(p) == ROOK ? "♜"
                                                             : "♛";
                    o << (color_of(p) == WHITE ? "\033[38;2;250;246;235m"
                                               : "\033[38;2;20;18;16m")
                      << "   " << glyph << "   ";
                } else {
                    o << "       ";
                }
                o << "\033[0m";
            }
            o << "    " << (size_t(row) < notes.size() ? notes[size_t(row)] : "") << "\033[K\n";
        }
    }
    std::cout << o.str() << std::flush;
}

int show(const std::string& title, const std::string& fen,
         const std::vector<std::string>& moves, const std::vector<std::string>& claims,
         int ms) {
    Position pos(fen);
    Color strong = WHITE;
    Table* t = table_for(pos, strong);
    if (!t) throw std::runtime_error("not KRK or KQK");
    std::cout << "\033[2J";
    const int first = to_moves(lookup(pos, *t, strong));
    std::vector<std::string> log;
    int wasted = 0, played = 0;
    std::string headline = "mate in " + std::to_string(first) + " with perfect play";
    const auto paint = [&](const std::string& status) {
        std::string side = status + "\n\n";
        for (std::size_t i = log.size() > 18 ? log.size() - 18 : 0; i < log.size(); ++i)
            side += log[i] + "\n";
        paint_board(pos, title, side);
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    };
    paint(headline);
    for (const std::string& text : moves) {
        const Move m = uci_to_move(pos, text);
        if (m == Move::none()) throw std::runtime_error("illegal move " + text);
        const bool strong_moved = pos.side_to_move() == strong;
        const int before = lookup(pos, *t, strong);
        const std::string san = move_to_san(pos, m);
        pos.do_move(m);
        const int after = lookup(pos, *t, strong);
        std::string note = san;
        note.resize(std::max<std::size_t>(san.size(), 9), ' ');
        if (strong_moved) {
            ++played;
            if (after == DRAW) {
                note += "  throws the win";
            } else {
                const int extra = (after + 1 - before) / 2;
                wasted += extra;
                note += extra
                            ? "  +" + std::to_string(extra) + (extra == 1 ? " move" : " moves")
                            : "  perfect";
            }
            if (size_t(played) <= claims.size() && claims[size_t(played - 1)] != "-")
                note += "   engine says mate in " + claims[size_t(played - 1)] + ", truth " +
                        std::to_string(to_moves(after));
            log.push_back(note);
        }
        const std::string now = after == 0      ? "checkmate"
                                : after == DRAW ? "draw"
                                                : "mate in " + std::to_string(to_moves(after));
        paint(now + "   played " + std::to_string(played) + ", wasted " +
              std::to_string(wasted));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(ms * 5));
    std::cout << "\033[2J\033[H";
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    bitboards::init();
    const std::vector<std::string> a(argv + 1, argv + argc);
    try {
        if (a.empty()) throw std::runtime_error("usage: see the top of horizon_tablebase.cpp");
        const std::string& cmd = a[0];
        if (cmd == "solve") {
            const int ms = a.size() > 2 && a[1] == "--watch" ? std::stoi(a[2]) : 0;
            for (Table* t : {&g_krk, &g_kqk}) {
                const auto t0 = std::chrono::steady_clock::now();
                solve(*t, ms);
                const std::chrono::duration<double> dt = std::chrono::steady_clock::now() - t0;
                if (!ms) {
                    report(*t);
                    std::cout << "solved in " << dt.count() << " s\n\n";
                }
                save(*t);
            }
            return 0;
        }
        load(g_krk);
        load(g_kqk);
        if (cmd == "verify") return verify(g_krk) + verify(g_kqk) ? 1 : 0;
        if (cmd == "krkopt") return krkopt(a.at(1));
        if (cmd == "probe") return probe(a.at(1));
        if (cmd == "line") {
            Position pos(a.at(1));
            Color strong = WHITE;
            Table* t = table_for(pos, strong);
            if (!t) throw std::runtime_error("not KRK or KQK");
            for (const std::string& m : perfect_line(pos, *t, strong)) std::cout << m << " ";
            std::cout << "\n";
            return 0;
        }
        if (cmd == "sample") {
            sample(std::stoi(a.at(1)), unsigned(std::stoul(a.at(2))), a.at(3));
            return 0;
        }
        if (cmd == "grade") return grade(a.at(1));
        if (cmd == "evalmap") return evalmap(a.at(1), a.size() > 2 ? a[2] : "");
        if (cmd == "show") {
            std::vector<std::string> moves, claims;
            int ms = 700;
            for (std::size_t i = 3; i < a.size(); ++i) {
                if (a[i] == "--ms") {
                    ms = std::stoi(a.at(++i));
                } else if (a[i] == "--claims") {
                    std::stringstream ss(a.at(++i));
                    for (std::string c; ss >> c;) claims.push_back(c);
                } else {
                    std::stringstream ss(a[i]);
                    for (std::string m; ss >> m;) moves.push_back(m);
                }
            }
            return show(a.at(1), a.at(2), moves, claims, ms);
        }
        throw std::runtime_error("unknown command " + cmd);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }
}
