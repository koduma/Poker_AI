// =====================================================================================
// poker_holdem_casino.cpp
// Authentic Heads-Up No-Limit Texas Hold'em Casino GUI Application (C++17 Single-File)
//
// [Strictly Preserved from Original poker.cpp]
//  - Global probability/pattern tables: pro[9], pattern[9], type[9]
//  - Weight parameters: prev_looked[9], sum_bet[9], looked[9], bed[9], led[9]
//  - Opponent observation arrays: enemy_sum_bet[9], enemy_looked[9]
//  - AI decision formula: div = 1 + sum(bed[h]/(led[h]+1)), ai = (bed[c]/(led[c]+1))/div,
//    cpubet = floor(money * ai * (0.5 + d_rnd()/100.0) / 2.0), c==2 (10% All-In), c>=3 (All-In)
//  - Hill-Climbing weight learning loop: 100x self_battle() evaluation & update when win > 50
//
// [Build & Run (Zero External SDKs)]
//  - Windows (MinGW g++): g++ -std=c++17 -O2 poker_holdem_casino.cpp -lws2_32 -o poker_holdem_casino.exe
//  - Linux / macOS:       g++ -std=c++17 -O2 poker_holdem_casino.cpp -pthread -o poker_holdem_casino
//  - Automated Self-Test: ./poker_holdem_casino --selftest
// =====================================================================================

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "ws2_32.lib")
  using socket_len_t = int;
#else
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  using SOCKET = int;
  constexpr SOCKET INVALID_SOCKET = -1;
  using socket_len_t = socklen_t;
#endif

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// =====================================================================================
// 1. Original poker.cpp Global Parameters & RNG (100% Preserved)
// =====================================================================================
double pro[9]         = {17.4, 61.2, 84.7, 89.5, 94.1, 97.1, 99.7, 99.87, 99.901};
int    pattern[9]     = {23294460, 58627800, 31433400, 6461620, 6180020, 4047644, 3473184, 224848, 41584};
string type[9]        = {"HIGH_CARD", "ONE_PAIR", "TWO_PAIR", "THREE_CARD", "STRAIGHT", "FLUSH", "FULL_HOUSE", "FOUR_CARD", "STRAIGHT_FLUSH"};
double prev_looked[9] = {153, 332, 189, 40, 25, 18, 17, 1, 1};
double sum_bet[9]     = {53177, 268171, 256026, 53878, 37735, 16679, 26441, 3000, 5000};
double looked[9];
double bed[9]         = {53177, 268171, 256026, 53878, 37735, 16679, 26441, 3000, 5000};
double led[9]         = {153, 332, 189, 40, 25, 18, 17, 1, 1};

static mt19937& globalRng() {
    static mt19937 mt(static_cast<uint32_t>(time(nullptr)) ^ 0x9E3779B9u);
    return mt;
}

int rnd(int mini, int maxi) {
    if (maxi < mini) return mini;
    uniform_int_distribution<int> dice(mini, maxi);
    return dice(globalRng());
}

double d_rnd() {
    uniform_real_distribution<double> dice(0.0, 1.0);
    return dice(globalRng()) * 100.0;
}

// =====================================================================================
// 2. Original poker.cpp gamestate & Hill-Climbing self_battle() Core (Preserved)
// =====================================================================================
struct gamestate {
    int mychip;
    int enemychip;
    int sb;
    int bb;
    int D;
    int pot;
    int mybet;
    int enemybet;
    int mycard;
    int cpucard;
    double myrank;
    double cpurank;
    bool myallin;
    bool enemyallin;
    int fight;

    void init() {
        mychip = 20000;
        enemychip = 20000;
        D = 0;
    }

    void deal() {
        sb = 100;
        bb = 200;
        pot = 0;
        mybet = 0;
        enemybet = 0;
        double deal1 = d_rnd();
        double deal2 = d_rnd();

        mycard = 0;
        for (int j = 0; j < 8; j++) {
            if (pro[j] < deal1 && deal1 <= pro[j + 1]) {
                mycard = j + 1;
                break;
            }
        }
        cpucard = 0;
        for (int j = 0; j < 8; j++) {
            if (pro[j] < deal2 && deal2 <= pro[j + 1]) {
                cpucard = j + 1;
                break;
            }
        }

        myrank  = (double)(pattern[mycard] - rnd(1, pattern[mycard])) * 100.0 / (double)pattern[mycard];
        cpurank = (double)(pattern[cpucard] - rnd(1, pattern[cpucard])) * 100.0 / (double)pattern[cpucard];
        myallin = false;
        enemyallin = false;
        fight = 0;

        if (D == 0) {
            int msb = min(mychip, sb);
            int ebb = min(enemychip, bb);
            mychip -= msb;
            enemychip -= ebb;
            mybet = msb;
            enemybet = ebb;
        } else {
            int mbb = min(mychip, bb);
            int esb = min(enemychip, sb);
            mychip -= mbb;
            enemychip -= esb;
            mybet = mbb;
            enemybet = esb;
        }
        pot = mybet + enemybet;
    }

    bool showdown() {
        if (mycard > cpucard) {
            mychip += pot;
        } else if (mycard == cpucard) {
            if (myrank < cpurank) {
                mychip += pot;
            } else if (myrank == cpurank) {
                mychip += pot / 2;
                enemychip += pot - (pot / 2);
            } else {
                enemychip += pot;
            }
        } else {
            enemychip += pot;
        }
        return true;
    }

    bool Ibetting(int bet) {
        if (mychip + mybet < bet) return false;
        if (enemybet > bet) return false;
        if (mybet > bet) return false;
        mychip -= bet - mybet;
        pot += bet - mybet;
        mybet = bet;
        D = (D + 1) % 2;
        if (mychip == 0) myallin = true;
        return true;
    }

    bool enemybetting(int bet) {
        if (enemychip + enemybet < bet) return false;
        if (mybet > bet) return false;
        if (enemybet > bet) return false;
        enemychip -= bet - enemybet;
        pot += bet - enemybet;
        enemybet = bet;
        D = (D + 1) % 2;
        if (enemychip == 0) enemyallin = true;
        return true;
    }

    bool Ifold() {
        D = (D + 1) % 2;
        enemychip += pot;
        pot = 0;
        mybet = 0;
        enemybet = 0;
        return true;
    }

    bool enemyfold() {
        D = (D + 1) % 2;
        mychip += pot;
        pot = 0;
        mybet = 0;
        enemybet = 0;
        return true;
    }
};

struct ClassicTrainerCore {
    double enemy_sum_bet[9] = {0};
    double enemy_looked[9]  = {0};

    int self_battle() {
        gamestate gs;
        gs.init();

        double obsTotal = 0.0;
        for (int h = 0; h < 9; h++) obsTotal += enemy_looked[h];
        const double* oppBet  = (obsTotal >= 5.0) ? enemy_sum_bet : bed;
        const double* oppLook = (obsTotal >= 5.0) ? enemy_looked  : led;

        for (int handGuard = 0; handGuard < 400; handGuard++) {
            if (gs.mychip <= 0) return 0;
            if (gs.enemychip <= 0) return 1;
            int handDealer = gs.D;
            gs.deal();
            if (gs.mychip <= 0 && gs.enemychip <= 0) return 0;

            for (int f = 0; f < 20; f++) {
                if (gs.D == 0) {
                    double div = 1.0;
                    for (int h = 0; h < 9; h++) div += sum_bet[h] / (looked[h] + 1.0);
                    int money = gs.mychip + gs.mybet;
                    double ai = (sum_bet[gs.mycard] / (looked[gs.mycard] + 1.0)) / div;
                    int mbet = (int)floor((double)money * ai * (0.5 + (d_rnd() / 100.0)) / 2.0);
                    if (gs.mycard >= 2) {
                        if (gs.mycard == 2) {
                            if (rnd(1, 100) <= 10) mbet = money;
                        } else {
                            mbet = money;
                        }
                    }
                    if (mbet > money) mbet = money;

                    bool ret = gs.Ibetting(mbet);
                    if (!ret) {
                        gs.Ifold();
                        break;
                    } else if (mbet == gs.enemybet || gs.mychip == 0 || gs.enemychip == 0) {
                        if (gs.mybet > gs.enemybet && gs.enemychip == 0) {
                            int diff = gs.mybet - gs.enemybet;
                            gs.mychip += diff; gs.pot -= diff; gs.mybet -= diff;
                        }
                        gs.showdown();
                        break;
                    }
                } else {
                    double div = 1.0;
                    for (int h = 0; h < 9; h++) div += oppBet[h] / (oppLook[h] + 1.0);
                    int money = gs.enemychip + gs.enemybet;
                    double ai = (oppBet[gs.cpucard] / (oppLook[gs.cpucard] + 1.0)) / div;
                    int cpubet = (int)floor((double)money * ai * (0.5 + (d_rnd() / 100.0)) / 2.0);
                    if (gs.cpucard >= 2) {
                        if (gs.cpucard == 2) {
                            if (rnd(1, 100) <= 10) cpubet = money;
                        } else {
                            cpubet = money;
                        }
                    }
                    if (cpubet > money) cpubet = money;

                    bool ret = gs.enemybetting(cpubet);
                    if (!ret) {
                        gs.enemyfold();
                        break;
                    } else if (cpubet == gs.mybet || gs.mychip == 0 || gs.enemychip == 0) {
                        if (gs.enemybet > gs.mybet && gs.mychip == 0) {
                            int diff = gs.enemybet - gs.mybet;
                            gs.enemychip += diff; gs.pot -= diff; gs.enemybet -= diff;
                        }
                        gs.showdown();
                        break;
                    }
                }
                gs.fight++;
            }
            gs.D = 1 - handDealer;
        }
        return (gs.mychip >= gs.enemychip) ? 1 : 0;
    }

    // Exact hill-climbing loop from poker.cpp main() lines 491-515
    int runHillClimbing(int iterations) {
        int updates = 0;
        for (int i = 0; i < iterations; i++) {
            memcpy(looked, prev_looked, sizeof(looked));
            for (int j = 0; j < 9; j++) {
                int low = (looked[j] < 0.1) ? 0 : -1;
                looked[j] += (double)rnd(low, 1);
            }
            int win = 0;
            for (int j = 0; j < 100; j++) {
                win += self_battle();
            }
            if (win > 50) {
                memcpy(prev_looked, looked, sizeof(looked));
                memcpy(led, prev_looked, sizeof(led));
                updates++;
            }
        }
        return updates;
    }
};

// =====================================================================================
// 3. Fast & Exact 7-Card Hand Evaluator (All 21 = 7C5 Combinations + Kickers)
// =====================================================================================
static const char* RANK_CHARS[13] = {"2","3","4","5","6","7","8","9","10","J","Q","K","A"};
static const char* RANK_SING[13]  = {"Two","Three","Four","Five","Six","Seven","Eight","Nine","Ten","Jack","Queen","King","Ace"};
static const char* RANK_PLUR[13]  = {"Twos","Threes","Fours","Fives","Sixes","Sevens","Eights","Nines","Tens","Jacks","Queens","Kings","Aces"};
static const char* SUIT_UTF8[4]   = {"♠","♥","♦","♣"};

inline int cardRank(int c) { return c >> 2; } // 0..12 (2..A)
inline int cardSuit(int c) { return c & 3; }  // 0..3

inline string cardLabel(int c) {
    return string(RANK_CHARS[cardRank(c)]) + SUIT_UTF8[cardSuit(c)];
}

struct Eval5Result {
    int cat;       // 0..8 matching poker.cpp type[9]
    int score;     // Monotonic 24-bit integer for exact comparison (category + all 5 kickers)
    int primary;   // Primary rank for human-readable description
    int secondary; // Secondary rank (for Two Pair / Full House)
};

inline Eval5Result eval5Cards(int c0, int c1, int c2, int c3, int c4) {
    const int s0 = c0 & 3, s1 = c1 & 3, s2 = c2 & 3, s3 = c3 & 3, s4 = c4 & 3;
    const bool isFlush = (s0 == s1 && s1 == s2 && s2 == s3 && s3 == s4);

    int cnt[13] = {0};
    cnt[c0 >> 2]++; cnt[c1 >> 2]++; cnt[c2 >> 2]++; cnt[c3 >> 2]++; cnt[c4 >> 2]++;

    int uniqueMask = 0;
    for (int r = 0; r < 13; r++) {
        if (cnt[r] > 0) uniqueMask |= (1 << r);
    }

    bool isStraight = false;
    int straightHigh = -1;
    if (uniqueMask == 0x100F) { // A-2-3-4-5 Wheel Straight
        isStraight = true;
        straightHigh = 3; // 5-high
    } else {
        for (int hi = 12; hi >= 4; hi--) {
            int winMask = 0x1F << (hi - 4);
            if ((uniqueMask & winMask) == winMask) {
                isStraight = true;
                straightHigh = hi;
                break;
            }
        }
    }

    if (isStraight && isFlush) {
        return {8, (8 << 20) | (straightHigh << 16), straightHigh, -1};
    }

    int groups[5];
    int gLen = 0;
    for (int r = 12; r >= 0; r--) {
        if (cnt[r] > 0) groups[gLen++] = (cnt[r] << 4) | r;
    }
    // Insertion sort descending by (count, rank)
    for (int i = 1; i < gLen; i++) {
        int key = groups[i];
        int j = i - 1;
        while (j >= 0 && groups[j] < key) {
            groups[j + 1] = groups[j];
            j--;
        }
        groups[j + 1] = key;
    }

    int g0c = groups[0] >> 4, g0r = groups[0] & 15;
    int g1c = (gLen > 1) ? (groups[1] >> 4) : 0;
    int g1r = (gLen > 1) ? (groups[1] & 15) : 0;

    int cat = 0;
    if (g0c == 4) cat = 7;
    else if (g0c == 3 && g1c == 2) cat = 6;
    else if (isFlush) cat = 5;
    else if (isStraight) {
        return {4, (4 << 20) | (straightHigh << 16), straightHigh, -1};
    }
    else if (g0c == 3) cat = 3;
    else if (g0c == 2 && g1c == 2) cat = 2;
    else if (g0c == 2) cat = 1;
    else cat = 0;

    int packed = 0;
    int shift = 16;
    for (int i = 0; i < gLen; i++) {
        int c = groups[i] >> 4;
        int r = groups[i] & 15;
        for (int k = 0; k < c; k++) {
            if (shift >= 0) {
                packed |= (r << shift);
                shift -= 4;
            }
        }
    }
    return {cat, (cat << 20) | packed, g0r, g1r};
}

inline string formatHandDescription(const Eval5Result& ev) {
    switch (ev.cat) {
        case 8: return (ev.primary == 12) ? "Royal Flush" : (string("Straight Flush, ") + RANK_SING[ev.primary] + " High");
        case 7: return string("Four of a Kind, ") + RANK_PLUR[ev.primary];
        case 6: return string("Full House, ") + RANK_PLUR[ev.primary] + " full of " + RANK_PLUR[ev.secondary];
        case 5: return string("Flush, ") + RANK_SING[ev.primary] + " High";
        case 4: return string("Straight, ") + RANK_SING[ev.primary] + " High";
        case 3: return string("Three of a Kind, ") + RANK_PLUR[ev.primary];
        case 2: return string("Two Pair, ") + RANK_PLUR[ev.primary] + " and " + RANK_PLUR[ev.secondary];
        case 1: return string("One Pair of ") + RANK_PLUR[ev.primary];
        default: return string("High Card, ") + RANK_SING[ev.primary];
    }
}

struct BestHandEval {
    int cat;
    int score;
    vector<int> bestFive;
    string desc;
    double rankPct; // 0..100 (smaller = stronger, matching poker.cpp myrank/cpurank)
};

BestHandEval evaluateBestHand(const vector<int>& cards) {
    int n = (int)cards.size();
    if (n < 5) {
        int r0 = cardRank(cards[0]), r1 = cardRank(cards[1]);
        int hi = max(r0, r1), lo = min(r0, r1);
        if (r0 == r1) {
            double pct = max(1.0, ((12.0 - hi) / 12.0) * 85.0);
            return {1, (1 << 20) | (hi << 16), cards, string("Pocket Pair of ") + RANK_PLUR[hi], pct};
        }
        string suited = (cardSuit(cards[0]) == cardSuit(cards[1])) ? " Suited" : " Offsuit";
        double pct = max(2.0, 100.0 - ((hi * 13.0 + lo) / 168.0) * 95.0);
        return {0, (hi << 16) | (lo << 12), cards, string(RANK_SING[hi]) + "-" + RANK_SING[lo] + suited, pct};
    }

    Eval5Result bestEv = {-1, -1, 0, 0};
    int bestIdx[5] = {0, 1, 2, 3, 4};
    for (int a = 0; a < n - 4; a++) {
        for (int b = a + 1; b < n - 3; b++) {
            for (int c = b + 1; c < n - 2; c++) {
                for (int d = c + 1; d < n - 1; d++) {
                    for (int e = d + 1; e < n; e++) {
                        Eval5Result ev = eval5Cards(cards[a], cards[b], cards[c], cards[d], cards[e]);
                        if (ev.score > bestEv.score) {
                            bestEv = ev;
                            bestIdx[0] = cards[a]; bestIdx[1] = cards[b];
                            bestIdx[2] = cards[c]; bestIdx[3] = cards[d]; bestIdx[4] = cards[e];
                        }
                    }
                }
            }
        }
    }
    int subRank = bestEv.score & 0xFFFFF;
    double rankPct = max(0.1, min(99.9, 100.0 * (1.0 - (double)subRank / (double)0xCCCCC)));
    vector<int> combo(bestIdx, bestIdx + 5);
    return {bestEv.cat, bestEv.score, combo, formatHandDescription(bestEv), rankPct};
}

// =====================================================================================
// 4. Lightweight 7-Card Adapter Layer (Texas Hold'em -> poker.cpp AI Interface)
// =====================================================================================
struct AdaptedFeatures {
    int cat; // 0..8 fed directly into bed[cat] / (led[cat] + 1.0)
    double rankPct;
    vector<int> bestFive;
    string desc;
};

AdaptedFeatures adaptHoldemHandToPokerCpp(const vector<int>& hole, const vector<int>& board) {
    vector<int> all = hole;
    all.insert(all.end(), board.begin(), board.end());
    if (all.size() >= 5) {
        BestHandEval ev = evaluateBestHand(all);
        return {ev.cat, ev.rankPct, ev.bestFive, ev.desc};
    }
    // Preflop (2 Hole Cards): Map starting strength percentile onto poker.cpp's pro[0..8]!
    int r0 = cardRank(hole[0]), r1 = cardRank(hole[1]);
    int hi = max(r0, r1), lo = min(r0, r1);
    bool suited = (cardSuit(hole[0]) == cardSuit(hole[1]));
    int gap = hi - lo;

    double strengthPct = 0.0;
    if (r0 == r1) {
        strengthPct = 56.0 + (hi / 12.0) * 34.5;
    } else {
        strengthPct = 10.0 + (hi * 3.8) + (lo * 2.1) + (suited ? 6.5 : 0.0) - min(gap, 4) * 1.8;
    }
    strengthPct = max(1.0, min(91.5, strengthPct));

    int effCat = 0;
    for (int j = 0; j < 8; j++) {
        if (pro[j] < strengthPct && strengthPct <= pro[j + 1]) {
            effCat = j + 1;
            break;
        }
    }
    BestHandEval preEv = evaluateBestHand(hole);
    return {effCat, preEv.rankPct, hole, preEv.desc + " -> " + type[effCat]};
}

struct AiDecisionOutput {
    double aiRatio;
    int meanBet;
    int sampledBet;
    double pFold;
    double pCall;
    double pRaise;
};

// Exact poker.cpp AI equation + analytical Fold/Call/Raise probabilities for Developer HUD
AiDecisionOutput computePokerCppDecision(
    int cat, int money, int myCurrentBet, int opponentBet, int minRaiseTo,
    const double* wBed, const double* wLed
) {
    double div = 1.0;
    for (int h = 0; h < 9; h++) {
        div += wBed[h] / (wLed[h] + 1.0);
    }
    double ai = (wBed[cat] / (wLed[cat] + 1.0)) / div;
    double baseScale = (double)money * ai / 2.0;

    double pFold = 0.0, pCall = 0.0, pRaise = 0.0;
    bool canCheckFree = (opponentBet <= myCurrentBet);

    if (cat >= 3) {
        pRaise = 1.0;
    } else {
        double allInOverride = (cat == 2) ? 0.10 : 0.0;
        double remMass = 1.0 - allInOverride;
        auto fracBelow = [&](double thresh) -> double {
            if (baseScale <= 1e-9) return (thresh > 0.0) ? 1.0 : 0.0;
            double uCrit = (thresh / baseScale) - 0.5;
            return max(0.0, min(1.0, uCrit));
        };
        double fBelowCall = canCheckFree ? 0.0 : fracBelow((double)min(money, opponentBet));
        double effRaiseThresh = (double)min(money, minRaiseTo);
        double fBelowRaise = max(fBelowCall, fracBelow(effRaiseThresh));

        pFold  = remMass * fBelowCall;
        pCall  = remMass * (fBelowRaise - fBelowCall);
        pRaise = allInOverride + remMass * (1.0 - fBelowRaise);
    }

    // Verbatim poker.cpp bet sampling (lines 338-352)
    int cpubet = (int)floor((double)money * ai * (0.5 + (d_rnd() / 100.0)) / 2.0);
    if (cat >= 2) {
        if (cat == 2) {
            if (rnd(1, 100) <= 10) cpubet = money;
        } else {
            cpubet = money;
        }
    }
    if (cpubet > money) cpubet = money;

    return {ai, (int)llround(baseScale), cpubet, pFold * 100.0, pCall * 100.0, pRaise * 100.0};
}

// =====================================================================================
// 5. Monte Carlo Equity Calculator & Full 4-Street No-Limit Hold'em Engine
// =====================================================================================
double computeMonteCarloEquity(
    const vector<int>& heroHole, const vector<int>& cpuHole, const vector<int>& board,
    bool useKnownCpuHole, int rollouts
) {
    if (heroHole.size() < 2) return 50.0;
    bool used[52] = {false};
    for (int c : heroHole) used[c] = true;
    for (int c : board) used[c] = true;
    if (useKnownCpuHole && cpuHole.size() == 2) {
        used[cpuHole[0]] = true;
        used[cpuHole[1]] = true;
    }

    int rem[52], remN = 0;
    for (int c = 0; c < 52; c++) {
        if (!used[c]) rem[remN++] = c;
    }

    int needBoard = 5 - (int)board.size();
    int needTotal = needBoard + (useKnownCpuHole ? 0 : 2);
    if (needTotal == 0) {
        vector<int> hAll = heroHole; hAll.insert(hAll.end(), board.begin(), board.end());
        vector<int> cAll = cpuHole;  cAll.insert(cAll.end(), board.begin(), board.end());
        int hs = evaluateBestHand(hAll).score;
        int cs = evaluateBestHand(cAll).score;
        return (hs > cs) ? 100.0 : ((hs == cs) ? 50.0 : 0.0);
    }

    double eqSum = 0.0;
    mt19937& rng = globalRng();
    vector<int> hCards(7), cCards(7);
    for (int it = 0; it < rollouts; it++) {
        for (int k = 0; k < needTotal; k++) {
            uniform_int_distribution<int> dist(k, remN - 1);
            int sw = dist(rng);
            swap(rem[k], rem[sw]);
        }
        hCards[0] = heroHole[0]; hCards[1] = heroHole[1];
        for (size_t i = 0; i < board.size(); i++) hCards[2 + i] = board[i];
        for (int i = 0; i < needBoard; i++) hCards[2 + board.size() + i] = rem[i];

        if (useKnownCpuHole) {
            cCards[0] = cpuHole[0]; cCards[1] = cpuHole[1];
        } else {
            cCards[0] = rem[needBoard]; cCards[1] = rem[needBoard + 1];
        }
        for (int i = 0; i < 5; i++) cCards[2 + i] = hCards[2 + i];

        int hs = evaluateBestHand(hCards).score;
        int cs = evaluateBestHand(cCards).score;
        if (hs > cs) eqSum += 1.0;
        else if (hs == cs) eqSum += 0.5;
    }
    return (eqSum / (double)rollouts) * 100.0;
}

struct BettingBounds {
    int toCall;
    bool canCheck;
    bool canRaise;
    int minRaiseTo;
    int maxRaiseTo;
};

struct HoldemEngine {
    static constexpr int SB_AMOUNT = 100;
    static constexpr int BB_AMOUNT = 200;
    static constexpr int STARTING_STACK = 20000;

    ClassicTrainerCore trainer;

    int handNumber = 0;
    int dealer = 1; // Toggled to 0 on Hand #1
    int street = 0; // 0=Preflop, 1=Flop, 2=Turn, 3=River, 4=Showdown
    vector<int> deck;
    int deckPos = 0;

    int heroStack = STARTING_STACK;
    int cpuStack  = STARTING_STACK;
    int heroStreetBet = 0;
    int cpuStreetBet  = 0;
    int heroHandInvested = 0;
    int cpuHandInvested  = 0;
    int pot = 0;
    int lastFullRaise = BB_AMOUNT;
    int actor = 0; // 0=Hero, 1=CPU, -1=Ended
    int actionsThisStreet = 0;

    vector<int> heroHole;
    vector<int> cpuHole;
    vector<int> board;

    bool handEnded = false;
    bool revealCpuCards = false;
    bool openCardsDebug = false;

    string winnerBannerTitle;
    string winnerBannerSub;
    vector<int> winningCards;
    string lastCpuBubble = "Ready";
    string lastSfx = "";
    int lastTrainUpdates = 0;

    AdaptedFeatures lastAiAdapt = {0, 50.0, {}, "-"};
    AiDecisionOutput lastAiDec  = {0.0, 0, 0, 0.0, 100.0, 0.0};
    double heroEquity = 50.0;

    int handsCompleted = 0;
    long long cumulativeNetChips = 0;
    int handStartHeroTotal = STARTING_STACK;
    deque<long long> historyNetChips = {0};
    deque<double> historyBb100 = {0.0};
    deque<string> logs;

    void pushLog(const string& s) {
        logs.push_back(s);
        while (logs.size() > 60) logs.pop_front();
    }

    void shuffleDeck() {
        deck.resize(52);
        for (int i = 0; i < 52; i++) deck[i] = i;
        shuffle(deck.begin(), deck.end(), globalRng());
        deckPos = 0;
    }

    BettingBounds getBounds(int player) const {
        int myStack  = (player == 0) ? heroStack : cpuStack;
        int myBet    = (player == 0) ? heroStreetBet : cpuStreetBet;
        int oppBet   = (player == 0) ? cpuStreetBet : heroStreetBet;
        int oppStack = (player == 0) ? cpuStack : heroStack;

        int toCall = max(0, oppBet - myBet);
        int myMaxTotal = myBet + myStack;
        bool canRaise = (oppStack > 0) && (myMaxTotal > oppBet) && (myStack > toCall);
        int rawMin = (oppBet == 0) ? BB_AMOUNT : (oppBet + lastFullRaise);
        int minRaiseTo = min(myMaxTotal, max(rawMin, oppBet + BB_AMOUNT));

        return {min(myStack, toCall), toCall == 0, canRaise, minRaiseTo, myMaxTotal};
    }

    void refundUncalledExcess(bool silent) {
        if (heroStreetBet > cpuStreetBet && cpuStack == 0) {
            int diff = heroStreetBet - cpuStreetBet;
            heroStreetBet -= diff;
            heroHandInvested -= diff;
            heroStack += diff;
            pot -= diff;
            if (!silent && diff > 0) pushLog("↩ Returned uncalled excess to You: $" + to_string(diff));
        } else if (cpuStreetBet > heroStreetBet && heroStack == 0) {
            int diff = cpuStreetBet - heroStreetBet;
            cpuStreetBet -= diff;
            cpuHandInvested -= diff;
            cpuStack += diff;
            pot -= diff;
            if (!silent && diff > 0) pushLog("↩ Returned uncalled excess to CPU: $" + to_string(diff));
        }
    }

    void startNewHand(bool silent = false) {
        if (!handEnded && handNumber > 0 && pot > 0) {
            heroStack += heroHandInvested;
            cpuStack  += cpuHandInvested;
            pot = 0;
            heroStreetBet = 0;
            cpuStreetBet  = 0;
            heroHandInvested = 0;
            cpuHandInvested  = 0;
        }
        if (heroStack <= 0 || cpuStack <= 0) {
            heroStack = STARTING_STACK;
            cpuStack  = STARTING_STACK;
            if (!silent) pushLog("↺ Match stacks replenished to $20,000 each.");
        }

        handNumber++;
        dealer = 1 - dealer;
        street = 0;
        shuffleDeck();
        board.clear();
        heroHole = {deck[deckPos++], deck[deckPos++]};
        cpuHole  = {deck[deckPos++], deck[deckPos++]};
        handEnded = false;
        revealCpuCards = false;
        winnerBannerTitle.clear();
        winnerBannerSub.clear();
        winningCards.clear();
        handStartHeroTotal = heroStack;

        if (dealer == 0) {
            int hb = min(heroStack, SB_AMOUNT);
            int cb = min(cpuStack, BB_AMOUNT);
            heroStack -= hb; cpuStack -= cb;
            heroStreetBet = hb; cpuStreetBet = cb;
            lastCpuBubble = "Posted BB $" + to_string(cb);
        } else {
            int cb = min(cpuStack, SB_AMOUNT);
            int hb = min(heroStack, BB_AMOUNT);
            cpuStack -= cb; heroStack -= hb;
            cpuStreetBet = cb; heroStreetBet = hb;
            lastCpuBubble = "Posted SB $" + to_string(cb);
        }

        heroHandInvested = heroStreetBet;
        cpuHandInvested  = cpuStreetBet;
        pot = heroStreetBet + cpuStreetBet;
        lastFullRaise = BB_AMOUNT;
        actionsThisStreet = 0;

        AdaptedFeatures hInit = adaptHoldemHandToPokerCpp(heroHole, {});
        trainer.enemy_looked[hInit.cat] += 1.0;

        if (!silent) {
            lastSfx = "card";
            pushLog("─── Hand #" + to_string(handNumber) + (dealer == 0 ? " (You=SB/D)" : " (CPU=SB/D)") + " ───");
        }

        if (heroStack == 0 || cpuStack == 0) {
            refundUncalledExcess(silent);
            runAllInShowdown(silent);
            return;
        }

        actor = dealer; // Heads-Up Preflop: Button/SB acts first
        refreshTelemetry(silent);
    }

    void refreshTelemetry(bool silent) {
        if (silent) return;
        lastAiAdapt = adaptHoldemHandToPokerCpp(cpuHole, board);
        BettingBounds cb = getBounds(1);
        int effMoney = min(cpuStack + cpuStreetBet, heroStack + heroStreetBet);
        lastAiDec = computePokerCppDecision(
            lastAiAdapt.cat, effMoney, cpuStreetBet, heroStreetBet, cb.minRaiseTo, bed, led
        );
        bool known = openCardsDebug || revealCpuCards;
        heroEquity = computeMonteCarloEquity(heroHole, cpuHole, board, known, 600);
    }

    void recordHandStats() {
        long long delta = (long long)heroStack - (long long)handStartHeroTotal;
        handsCompleted++;
        cumulativeNetChips += delta;
        double bb100 = ((double)cumulativeNetChips / (double)BB_AMOUNT) * (100.0 / (double)handsCompleted);
        historyNetChips.push_back(cumulativeNetChips);
        historyBb100.push_back(round(bb100 * 10.0) / 10.0);
        while (historyNetChips.size() > 200) {
            historyNetChips.pop_front();
            historyBb100.pop_front();
        }
    }

    void resolveShowdown(bool silent) {
        street = 4;
        handEnded = true;
        revealCpuCards = true;
        actor = -1;

        vector<int> hAll = heroHole; hAll.insert(hAll.end(), board.begin(), board.end());
        vector<int> cAll = cpuHole;  cAll.insert(cAll.end(), board.begin(), board.end());
        BestHandEval hEv = evaluateBestHand(hAll);
        BestHandEval cEv = evaluateBestHand(cAll);

        if (hEv.score > cEv.score) {
            heroStack += pot;
            winningCards = hEv.bestFive;
            winnerBannerTitle = "🏆 You Win $" + to_string(pot) + " — " + hEv.desc;
            winnerBannerSub   = "Beat CPU's " + cEv.desc;
            if (!silent) lastSfx = "win";
        } else if (cEv.score > hEv.score) {
            cpuStack += pot;
            winningCards = cEv.bestFive;
            winnerBannerTitle = "CPU Wins $" + to_string(pot) + " — " + cEv.desc;
            winnerBannerSub   = "Your best 5-card hand: " + hEv.desc;
            if (!silent) lastSfx = "fold";
        } else {
            int half = pot / 2;
            int odd  = pot - half * 2;
            if (1 - dealer == 0) { heroStack += half + odd; cpuStack += half; }
            else                 { cpuStack += half + odd;  heroStack += half; }
            winningCards = hEv.bestFive;
            winnerBannerTitle = "Split Pot ($" + to_string(pot) + ") — " + hEv.desc;
            winnerBannerSub   = "Identical 5-card showdown rank";
            if (!silent) lastSfx = "chip";
        }

        if (!silent) {
            pushLog("Showdown: You [" + hEv.desc + "] vs CPU [" + cEv.desc + "]");
        }
        pot = 0;
        heroStreetBet = 0;
        cpuStreetBet = 0;
        recordHandStats();
        refreshTelemetry(silent);
    }

    void runAllInShowdown(bool silent) {
        revealCpuCards = true;
        actor = -1;
        while (board.size() < 5) {
            board.push_back(deck[deckPos++]);
        }
        resolveShowdown(silent);
    }

    void advanceStreet(bool silent) {
        heroStreetBet = 0;
        cpuStreetBet = 0;
        lastFullRaise = BB_AMOUNT;
        actionsThisStreet = 0;

        if (street == 0) {
            street = 1;
            board.push_back(deck[deckPos++]);
            board.push_back(deck[deckPos++]);
            board.push_back(deck[deckPos++]);
            if (!silent) {
                lastSfx = "card";
                pushLog("Flop: " + cardLabel(board[0]) + " " + cardLabel(board[1]) + " " + cardLabel(board[2]));
            }
        } else if (street == 1) {
            street = 2;
            board.push_back(deck[deckPos++]);
            if (!silent) { lastSfx = "card"; pushLog("Turn: " + cardLabel(board[3])); }
        } else if (street == 2) {
            street = 3;
            board.push_back(deck[deckPos++]);
            if (!silent) { lastSfx = "card"; pushLog("River: " + cardLabel(board[4])); }
        } else {
            resolveShowdown(silent);
            return;
        }

        AdaptedFeatures hAd = adaptHoldemHandToPokerCpp(heroHole, board);
        trainer.enemy_looked[hAd.cat] += 1.0;

        // Postflop Heads-Up: Out-of-Position (BB = 1 - dealer) acts first
        actor = 1 - dealer;
        lastCpuBubble = "Checking board...";
        refreshTelemetry(silent);
    }

    void applyAction(int player, const string& kind, int targetTotal, bool silent = false) {
        if (handEnded || actor != player) return;
        bool isHero = (player == 0);
        string who = isHero ? "You" : "CPU";
        static const char* ST_NAMES[5] = {"Preflop", "Flop", "Turn", "River", "Showdown"};

        if (kind == "fold") {
            if (!silent) lastSfx = "fold";
            handEnded = true;
            actor = -1;
            if (isHero) {
                cpuStack += pot;
                winnerBannerTitle = "You Folded — CPU Wins $" + to_string(pot);
                winnerBannerSub   = string("Hand ended on ") + ST_NAMES[street];
            } else {
                heroStack += pot;
                lastCpuBubble = "Fold";
                winnerBannerTitle = "CPU Folded — You Win $" + to_string(pot) + "!";
                winnerBannerSub   = string("Opponent surrendered pot on ") + ST_NAMES[street];
            }
            pot = 0; heroStreetBet = 0; cpuStreetBet = 0;
            recordHandStats();
            if (!silent) pushLog(who + " folded.");
            refreshTelemetry(silent);
            return;
        }

        if (kind == "call") {
            int oppBet  = isHero ? cpuStreetBet : heroStreetBet;
            int myBet   = isHero ? heroStreetBet : cpuStreetBet;
            int myStack = isHero ? heroStack : cpuStack;
            int diff    = min(myStack, max(0, oppBet - myBet));

            if (isHero) {
                heroStack -= diff;
                heroStreetBet += diff;
                heroHandInvested += diff;
                if (diff > 0) {
                    AdaptedFeatures hAd = adaptHoldemHandToPokerCpp(heroHole, board);
                    trainer.enemy_sum_bet[hAd.cat] += (double)heroStreetBet;
                }
            } else {
                cpuStack -= diff;
                cpuStreetBet += diff;
                cpuHandInvested += diff;
                lastCpuBubble = (diff == 0) ? "Check" : ("Call $" + to_string(diff));
            }
            pot += diff;
            actionsThisStreet++;
            refundUncalledExcess(silent);

            if (!silent) {
                lastSfx = (diff > 0) ? "chip" : "card";
                pushLog(who + (diff == 0 ? " checked." : (" called $" + to_string(diff) + ".")));
            }

            if (heroStack == 0 || cpuStack == 0) {
                runAllInShowdown(silent);
                return;
            }
            if (actionsThisStreet >= 2 && heroStreetBet == cpuStreetBet) {
                advanceStreet(silent);
                return;
            }
            actor = 1 - player;
            refreshTelemetry(silent);
            return;
        }

        if (kind == "raise") {
            BettingBounds b = getBounds(player);
            if (!b.canRaise) {
                applyAction(player, "call", 0, silent);
                return;
            }
            int clamped = max(b.minRaiseTo, min(b.maxRaiseTo, targetTotal));
            int oppBet  = isHero ? cpuStreetBet : heroStreetBet;
            int myBet   = isHero ? heroStreetBet : cpuStreetBet;
            int addChips = clamped - myBet;
            if (addChips <= 0) {
                applyAction(player, "call", 0, silent);
                return;
            }

            int raiseDelta = clamped - oppBet;
            if (raiseDelta >= lastFullRaise) lastFullRaise = raiseDelta;

            if (isHero) {
                heroStack -= addChips;
                heroStreetBet = clamped;
                heroHandInvested += addChips;
                AdaptedFeatures hAd = adaptHoldemHandToPokerCpp(heroHole, board);
                trainer.enemy_sum_bet[hAd.cat] += (double)clamped;
            } else {
                cpuStack -= addChips;
                cpuStreetBet = clamped;
                cpuHandInvested += addChips;
                lastCpuBubble = (oppBet == 0 ? "Bet $" : "Raise to $") + to_string(clamped);
            }
            pot += addChips;
            actionsThisStreet++;

            if (!silent) {
                lastSfx = "chip";
                pushLog(who + (oppBet == 0 ? " bet $" : " raised to $") + to_string(clamped) + ".");
            }
            actor = 1 - player;
            refreshTelemetry(silent);
        }
    }

    void stepCpu(bool silent = false) {
        if (handEnded || actor != 1) return;
        BettingBounds b = getBounds(1);
        AdaptedFeatures ad = adaptHoldemHandToPokerCpp(cpuHole, board);
        int effMoney = min(cpuStack + cpuStreetBet, heroStack + heroStreetBet);
        AiDecisionOutput dec = computePokerCppDecision(
            ad.cat, effMoney, cpuStreetBet, heroStreetBet, b.minRaiseTo, bed, led
        );
        lastAiAdapt = ad;
        lastAiDec   = dec;

        int cpubet = dec.sampledBet;
        if (b.canCheck) {
            if (b.canRaise && cpubet >= b.minRaiseTo) applyAction(1, "raise", cpubet, silent);
            else applyAction(1, "call", 0, silent);
        } else {
            if (cpubet < min(effMoney, heroStreetBet)) applyAction(1, "fold", 0, silent);
            else if (b.canRaise && cpubet >= b.minRaiseTo) applyAction(1, "raise", cpubet, silent);
            else applyAction(1, "call", 0, silent);
        }
    }

    void runBenchmarkHands(int numHands) {
        for (int h = 0; h < numHands; h++) {
            startNewHand(true);
            int guard = 0;
            while (!handEnded && guard < 40) {
                guard++;
                int p = actor;
                BettingBounds b = getBounds(p);
                const vector<int>& hole = (p == 0) ? heroHole : cpuHole;
                int myBet  = (p == 0) ? heroStreetBet : cpuStreetBet;
                int oppBet = (p == 0) ? cpuStreetBet  : heroStreetBet;
                AdaptedFeatures ad = adaptHoldemHandToPokerCpp(hole, board);
                int effMoney = min(heroStack + heroStreetBet, cpuStack + cpuStreetBet);
                const double* wB = (p == 0) ? sum_bet : bed;
                const double* wL = (p == 0) ? prev_looked : led;
                AiDecisionOutput dec = computePokerCppDecision(ad.cat, effMoney, myBet, oppBet, b.minRaiseTo, wB, wL);
                int target = dec.sampledBet;
                if (b.canCheck) {
                    if (b.canRaise && target >= b.minRaiseTo) applyAction(p, "raise", target, true);
                    else applyAction(p, "call", 0, true);
                } else {
                    if (target < min(effMoney, oppBet)) applyAction(p, "fold", 0, true);
                    else if (b.canRaise && target >= b.minRaiseTo) applyAction(p, "raise", target, true);
                    else applyAction(p, "call", 0, true);
                }
            }
        }
        pushLog("⏩ Completed " + to_string(numHands) + "-hand C++ high-speed Hold'em benchmark.");
        startNewHand(false);
    }

    void resetAll() {
        heroStack = STARTING_STACK;
        cpuStack  = STARTING_STACK;
        handsCompleted = 0;
        cumulativeNetChips = 0;
        historyNetChips = {0};
        historyBb100 = {0.0};
        logs.clear();
        pushLog("↺ Match & BB/100 trajectory reset to $20,000.");
        startNewHand(false);
    }

    static string jsonEscape(const string& s) {
        ostringstream o;
        for (unsigned char c : s) {
            switch (c) {
                case '"':  o << "\\\""; break;
                case '\\': o << "\\\\"; break;
                case '\n': o << "\\n"; break;
                case '\r': o << "\\r"; break;
                case '\t': o << "\\t"; break;
                default:
                    if (c < 0x20) o << "\\u00" << hex << setw(2) << setfill('0') << (int)c << dec;
                    else o << (char)c;
            }
        }
        return o.str();
    }

    string toJson() {
        ostringstream ss;
        ss << fixed << setprecision(3);
        ss << "{";
        ss << "\"handNumber\":" << handNumber << ",";
        ss << "\"dealer\":" << dealer << ",";
        ss << "\"street\":" << street << ",";
        ss << "\"heroStack\":" << heroStack << ",";
        ss << "\"cpuStack\":" << cpuStack << ",";
        ss << "\"heroStreetBet\":" << heroStreetBet << ",";
        ss << "\"cpuStreetBet\":" << cpuStreetBet << ",";
        ss << "\"pot\":" << pot << ",";
        ss << "\"lastFullRaise\":" << lastFullRaise << ",";
        ss << "\"actor\":" << actor << ",";
        ss << "\"handEnded\":" << (handEnded ? "true" : "false") << ",";
        ss << "\"revealCpuCards\":" << (revealCpuCards ? "true" : "false") << ",";
        ss << "\"openCardsDebug\":" << (openCardsDebug ? "true" : "false") << ",";

        auto writeIntVec = [&](const char* key, const vector<int>& v) {
            ss << "\"" << key << "\":[";
            for (size_t i = 0; i < v.size(); i++) {
                if (i) ss << ",";
                ss << v[i];
            }
            ss << "],";
        };
        writeIntVec("heroHole", heroHole);
        writeIntVec("cpuHole", cpuHole);
        writeIntVec("board", board);
        writeIntVec("winningCards", winningCards);

        ss << "\"winnerBannerTitle\":\"" << jsonEscape(winnerBannerTitle) << "\",";
        ss << "\"winnerBannerSub\":\"" << jsonEscape(winnerBannerSub) << "\",";
        ss << "\"lastCpuBubble\":\"" << jsonEscape(lastCpuBubble) << "\",";
        ss << "\"sfx\":\"" << jsonEscape(lastSfx) << "\",";
        lastSfx.clear();

        ss << "\"trainUpdates\":" << lastTrainUpdates << ",";
        ss << "\"heroEquity\":" << heroEquity << ",";
        ss << "\"handsCompleted\":" << handsCompleted << ",";
        ss << "\"cumulativeNetChips\":" << cumulativeNetChips << ",";

        ss << "\"historyNetChips\":[";
        for (size_t i = 0; i < historyNetChips.size(); i++) {
            if (i) ss << ",";
            ss << historyNetChips[i];
        }
        ss << "],\"historyBb100\":[";
        for (size_t i = 0; i < historyBb100.size(); i++) {
            if (i) ss << ",";
            ss << setprecision(1) << historyBb100[i];
        }
        ss << setprecision(3) << "],\"bed\":[";
        for (int i = 0; i < 9; i++) { if (i) ss << ","; ss << bed[i]; }
        ss << "],\"led\":[";
        for (int i = 0; i < 9; i++) { if (i) ss << ","; ss << led[i]; }
        ss << "],\"logs\":[";
        for (size_t i = 0; i < logs.size(); i++) {
            if (i) ss << ",";
            ss << "\"" << jsonEscape(logs[i]) << "\"";
        }
        ss << "],\"aiTelemetry\":{";
        ss << "\"cat\":" << lastAiAdapt.cat << ",";
        ss << "\"desc\":\"" << jsonEscape(lastAiAdapt.desc) << "\",";
        ss << "\"bestFive\":[";
        for (size_t i = 0; i < lastAiAdapt.bestFive.size(); i++) {
            if (i) ss << ",";
            ss << lastAiAdapt.bestFive[i];
        }
        ss << "],";
        ss << "\"aiRatio\":" << lastAiDec.aiRatio << ",";
        ss << "\"meanBet\":" << lastAiDec.meanBet << ",";
        ss << "\"rankPct\":" << lastAiAdapt.rankPct << ",";
        ss << "\"pFold\":" << lastAiDec.pFold << ",";
        ss << "\"pCall\":" << lastAiDec.pCall << ",";
        ss << "\"pRaise\":" << lastAiDec.pRaise;
        ss << "}}";
        return ss.str();
    }
};

// =====================================================================================
// 6. Embedded Casino HTML UI + Minimal Cross-Platform Local HTTP/1.1 Server
// =====================================================================================
static const char* EMBEDDED_CASINO_HTML = R"CASINO_HTML(<!DOCTYPE html>
<html lang="ja">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Royal Emerald — Heads-Up No-Limit Texas Hold'em Casino &amp; AI HUD</title>
<script src="https://cdn.tailwindcss.com/3.4.17"></script>
<style>
  @import url('https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700;800&family=JetBrains+Mono:wght@400;600;700&display=swap');
  :root {
    --felt-dark: #073b27;
    --felt-mid: #0d5c3d;
    --felt-light: #137a51;
    --rail-wood: #2b1810;
    --gold: #eab308;
  }
  * { box-sizing: border-box; user-select: none; }
  body {
    margin: 0;
    font-family: 'Inter', system-ui, -apple-system, sans-serif;
    background: radial-gradient(circle at 50% 25%, #16222f 0%, #090d14 100%);
    color: #f8fafc;
    min-height: 100vh;
    overflow-x: hidden;
  }
  .mono { font-family: 'JetBrains Mono', ui-monospace, monospace; }

  /* Casino Table */
  .casino-rail {
    background: linear-gradient(145deg, #432315 0%, #1f0f08 55%, #3a1d11 100%);
    border: 3px solid #855836;
    box-shadow:
      0 24px 60px rgba(0, 0, 0, 0.78),
      inset 0 2px 6px rgba(255, 215, 130, 0.25),
      inset 0 -6px 16px rgba(0, 0, 0, 0.8);
  }
  .casino-felt {
    background: radial-gradient(ellipse at 50% 48%, var(--felt-light) 0%, var(--felt-mid) 52%, var(--felt-dark) 100%);
    border: 2px solid rgba(234, 179, 8, 0.35);
    box-shadow: inset 0 0 55px rgba(0, 0, 0, 0.62);
    position: relative;
  }
  .felt-ring {
    border: 1.5px solid rgba(250, 204, 21, 0.2);
    pointer-events: none;
  }

  /* Playing Cards */
  .card-slot {
    width: 60px;
    height: 84px;
    perspective: 700px;
    position: relative;
  }
  @media (min-width: 640px) {
    .card-slot { width: 66px; height: 92px; }
  }
  .playing-card {
    width: 100%;
    height: 100%;
    border-radius: 9px;
    position: relative;
    transform-style: preserve-3d;
    transition: transform 0.38s cubic-bezier(0.22, 1, 0.36, 1), box-shadow 0.25s ease;
    box-shadow: 0 6px 14px rgba(0, 0, 0, 0.48);
  }
  .playing-card.deal-anim {
    animation: slideDeal 0.34s cubic-bezier(0.16, 1, 0.3, 1);
  }
  .playing-card.flip-anim {
    animation: flipReveal 0.38s cubic-bezier(0.22, 1, 0.36, 1);
  }
  @keyframes flipReveal {
    0% { transform: rotateY(90deg) scale(0.92); }
    100% { transform: rotateY(0deg) scale(1); }
  }
  @keyframes slideDeal {
    from { opacity: 0; transform: translateY(-28px) scale(0.82); }
    to { opacity: 1; transform: translateY(0) scale(1); }
  }
  .playing-card.best-five {
    transform: translateY(-7px);
    box-shadow: 0 0 0 2.5px #facc15, 0 12px 22px rgba(250, 204, 21, 0.42);
  }
  .card-face-front {
    background: linear-gradient(165deg, #ffffff 0%, #f1f5f9 100%);
    border: 1px solid #cbd5e1;
    border-radius: 9px;
    width: 100%;
    height: 100%;
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    padding: 5px 6px;
  }
  .card-face-back {
    background:
      repeating-linear-gradient(45deg, #991b1b 0px, #991b1b 5px, #7f1d1d 5px, #7f1d1d 10px);
    border: 3px solid #f8fafc;
    border-radius: 9px;
    width: 100%;
    height: 100%;
    display: flex;
    align-items: center;
    justify-content: center;
    box-shadow: inset 0 0 0 2px #eab308;
  }
  .card-empty {
    width: 100%;
    height: 100%;
    border-radius: 9px;
    border: 1.5px dashed rgba(255, 255, 255, 0.18);
    background: rgba(0, 0, 0, 0.14);
  }

  /* Casino Chip Visuals */
  .chip-stack {
    display: inline-flex;
    align-items: center;
    gap: 6px;
    transition: transform 0.28s cubic-bezier(0.22, 1, 0.36, 1);
  }
  .chip-disc {
    width: 22px;
    height: 22px;
    border-radius: 9999px;
    border: 2.5px dashed #f8fafc;
    box-shadow: 0 3px 6px rgba(0,0,0,0.55);
    display: inline-flex;
    align-items: center;
    justify-content: center;
    font-size: 9px;
    font-weight: 800;
  }
  .chip-pulse {
    animation: chipFly 0.34s cubic-bezier(0.18, 0.89, 0.32, 1.28);
  }
  @keyframes chipFly {
    0% { transform: scale(0.72) translateY(10px); opacity: 0.5; }
    100% { transform: scale(1) translateY(0); opacity: 1; }
  }

  .dealer-puck {
    width: 28px;
    height: 28px;
    border-radius: 9999px;
    background: radial-gradient(circle at 35% 30%, #fef08a, #ca8a04);
    color: #111827;
    font-weight: 800;
    font-size: 12px;
    border: 2px solid #fffbeb;
    box-shadow: 0 3px 8px rgba(0,0,0,0.6);
    display: inline-flex;
    align-items: center;
    justify-content: center;
  }

  input[type="range"] {
    accent-color: #eab308;
  }
</style>
</head>
<body class="flex flex-col min-h-screen">

<!-- Top Header Bar -->
<header class="w-full bg-slate-950/90 border-b border-amber-500/25 px-3 sm:px-5 py-2.5 flex flex-wrap items-center justify-between gap-2 z-20">
  <div class="flex items-center gap-2.5">
    <div class="w-8 h-8 rounded-full bg-gradient-to-br from-amber-400 to-amber-700 flex items-center justify-center text-slate-950 font-extrabold shadow">♠</div>
    <div>
      <h1 class="text-sm sm:text-base font-bold tracking-wide text-amber-300 leading-tight">ROYAL EMERALD HOLD'EM</h1>
      <p class="text-[11px] text-slate-400 leading-none">No-Limit Heads-Up • C++ Weight-Preserved AI Engine (<span id="engineModeLabel" class="text-emerald-400 mono">In-Browser Native</span>)</p>
    </div>
  </div>

  <div class="flex flex-wrap items-center gap-2">
    <span class="px-2.5 py-1 rounded-full bg-slate-900 border border-slate-700 text-xs mono text-slate-300">
      Hand <strong id="hdrHandNum" class="text-amber-300">#1</strong> • SB/BB <strong class="text-slate-100">100/200</strong>
    </span>
    <button id="btnToggleMute" type="button" class="px-2.5 py-1 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-700 text-xs font-medium text-slate-200 transition">
      🔊 Sound: ON
    </button>
    <button id="btnOpenCards" type="button" class="px-2.5 py-1 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-700 text-xs font-medium text-slate-200 transition">
      👁️ AI Cards: Hidden
    </button>
    <button id="btnToggleHud" type="button" class="px-3 py-1 rounded-lg bg-amber-500/20 hover:bg-amber-500/30 border border-amber-400/50 text-xs font-semibold text-amber-300 transition">
      🧠 Dev HUD: ON
    </button>
    <button id="btnResetMatch" type="button" class="px-2.5 py-1 rounded-lg bg-rose-950/80 hover:bg-rose-900 border border-rose-700/60 text-xs font-medium text-rose-200 transition">
      ↺ Reset $20,000
    </button>
  </div>
</header>

<!-- Main Content Split: Casino Table + Collapsible Developer HUD -->
<main class="flex-1 w-full max-w-[1440px] mx-auto px-2.5 py-2 sm:px-4 sm:py-2.5 flex flex-col lg:flex-row gap-3 items-stretch">

  <!-- Left / Center: Casino Table & Betting Controls -->
  <section id="tableColumn" class="flex-1 flex flex-col justify-between gap-2.5 min-w-0">

    <!-- Casino Oval Table -->
    <div class="casino-rail rounded-[34px] sm:rounded-[54px] p-2.5 sm:p-3.5 flex-1 flex flex-col justify-between min-h-[360px]">
      <div class="casino-felt rounded-[26px] sm:rounded-[44px] p-3 sm:p-4 flex-1 flex flex-col justify-between relative overflow-hidden">

        <div class="felt-ring absolute inset-4 sm:inset-7 rounded-[24px] sm:rounded-[42px]"></div>

        <!-- Street Progress Ribbon -->
        <div class="relative z-10 flex items-center justify-between gap-2 flex-wrap">
          <div class="flex items-center gap-1.5 bg-black/35 px-3 py-1 rounded-full border border-white/10 text-[11px] font-semibold tracking-wider">
            <span id="stBadge0" class="px-2 py-0.5 rounded-full">PREFLOP</span>
            <span class="text-white/30">›</span>
            <span id="stBadge1" class="px-2 py-0.5 rounded-full">FLOP</span>
            <span class="text-white/30">›</span>
            <span id="stBadge2" class="px-2 py-0.5 rounded-full">TURN</span>
            <span class="text-white/30">›</span>
            <span id="stBadge3" class="px-2 py-0.5 rounded-full">RIVER</span>
            <span class="text-white/30">›</span>
            <span id="stBadge4" class="px-2 py-0.5 rounded-full">SHOWDOWN</span>
          </div>
          <div id="turnStatusPill" class="px-3 py-1 rounded-full bg-amber-400/20 border border-amber-300/40 text-amber-200 text-xs font-semibold">
            Your Action
          </div>
        </div>

        <!-- Villain (CPU AI) Seat -->
        <div class="relative z-10 flex flex-col items-center gap-2 mt-1">
          <div class="flex items-center gap-3 bg-slate-950/75 border border-slate-700/80 px-4 py-2 rounded-2xl shadow-lg">
            <div class="relative">
              <div class="w-10 h-10 rounded-full bg-gradient-to-br from-indigo-500 to-purple-800 flex items-center justify-center font-bold text-sm border border-indigo-300/50">AI</div>
              <span id="cpuDealerPuck" class="dealer-puck absolute -bottom-1.5 -right-2 hidden">D</span>
            </div>
            <div>
              <div class="flex items-center gap-2">
                <span class="text-xs font-bold text-slate-200">CPU AI (bed/led Engine)</span>
                <span id="cpuBlindTag" class="text-[10px] px-1.5 py-0.5 rounded bg-slate-800 text-amber-300 mono">BB</span>
                <span id="cpuAllInBadge" class="hidden text-[10px] px-1.5 py-0.5 rounded bg-rose-600 text-white font-bold animate-pulse">ALL-IN</span>
              </div>
              <div class="text-sm font-extrabold text-emerald-300 mono" id="cpuStackText">$19,800</div>
            </div>
            <div id="cpuHoleContainer" class="flex items-center gap-1.5 ml-2"></div>
          </div>

          <!-- CPU Action Bubble & Street Bet -->
          <div class="flex items-center gap-3 min-h-[28px]">
            <span id="cpuActionBubble" class="px-2.5 py-0.5 rounded-full bg-black/45 border border-white/15 text-xs text-slate-200">Posted Blind</span>
            <div id="cpuBetChipBox" class="chip-stack bg-black/40 px-2.5 py-0.5 rounded-full border border-amber-400/30">
              <span class="chip-disc bg-rose-600 text-white">$</span>
              <span id="cpuStreetBetText" class="text-xs font-bold text-amber-200 mono">$200</span>
            </div>
          </div>
        </div>

        <!-- Center Board: Community Cards & Main Pot -->
        <div class="relative z-10 my-2 flex flex-col items-center gap-2.5">
          <!-- Main Pot Display -->
          <div id="potBanner" class="flex items-center gap-2.5 bg-black/50 border border-amber-400/45 px-4 py-1.5 rounded-full shadow-md">
            <div class="flex -space-x-1.5">
              <span class="chip-disc bg-amber-500 text-slate-950">P</span>
              <span class="chip-disc bg-emerald-600 text-white">$</span>
            </div>
            <span class="text-xs uppercase tracking-wider text-amber-200/90 font-semibold">Total Pot</span>
            <span id="potAmountText" class="text-base sm:text-lg font-extrabold text-amber-300 mono">$300</span>
          </div>

          <!-- 5 Community Card Slots -->
          <div id="boardContainer" class="flex items-center justify-center gap-1.5 sm:gap-2.5 py-1"></div>

          <!-- Showdown / Result Banner -->
          <div id="showdownBanner" class="hidden bg-slate-950/90 border border-amber-400/70 px-4 py-2 rounded-xl text-center shadow-xl max-w-lg">
            <div id="showdownHeadline" class="text-sm sm:text-base font-extrabold text-amber-300"></div>
            <div id="showdownDetail" class="text-xs text-slate-300 mt-0.5"></div>
          </div>
        </div>

        <!-- Hero (Human Player) Seat -->
        <div class="relative z-10 flex flex-col items-center gap-2 mb-1">
          <!-- Hero Street Bet -->
          <div class="flex items-center gap-3 min-h-[28px]">
            <div id="heroBetChipBox" class="chip-stack bg-black/40 px-2.5 py-0.5 rounded-full border border-amber-400/30">
              <span class="chip-disc bg-sky-600 text-white">$</span>
              <span id="heroStreetBetText" class="text-xs font-bold text-amber-200 mono">$100</span>
            </div>
            <span id="heroBestHandBadge" class="px-2.5 py-0.5 rounded-full bg-emerald-950/85 border border-emerald-400/40 text-xs font-semibold text-emerald-200">
              High Card
            </span>
          </div>

          <div class="flex items-center gap-3 bg-slate-950/80 border border-amber-500/40 px-4 py-2 rounded-2xl shadow-lg">
            <div id="heroHoleContainer" class="flex items-center gap-1.5 mr-1"></div>
            <div>
              <div class="flex items-center gap-2">
                <span class="text-xs font-bold text-amber-200">YOU ( Challenger )</span>
                <span id="heroBlindTag" class="text-[10px] px-1.5 py-0.5 rounded bg-slate-800 text-amber-300 mono">SB • D</span>
                <span id="heroAllInBadge" class="hidden text-[10px] px-1.5 py-0.5 rounded bg-rose-600 text-white font-bold animate-pulse">ALL-IN</span>
              </div>
              <div class="text-sm font-extrabold text-emerald-300 mono" id="heroStackText">$19,900</div>
            </div>
            <div class="relative">
              <span id="heroDealerPuck" class="dealer-puck">D</span>
            </div>
          </div>
        </div>

      </div>
    </div>

    <!-- Bottom One-Click Mouse Control Deck -->
    <div class="bg-slate-900/95 border border-slate-700/90 rounded-2xl p-2.5 sm:p-3 shadow-xl flex flex-col gap-2">
      <!-- Primary Action Row -->
      <div id="bettingControlsRow" class="flex flex-wrap items-center justify-between gap-2.5">
        <div class="flex items-center gap-2 flex-1 sm:flex-initial">
          <button id="btnFold" type="button" class="flex-1 sm:flex-initial px-5 py-2.5 rounded-xl bg-rose-700 hover:bg-rose-600 disabled:opacity-40 disabled:pointer-events-none text-white font-bold text-sm shadow transition">
            Fold
          </button>
          <button id="btnCheckCall" type="button" class="flex-1 sm:flex-initial px-6 py-2.5 rounded-xl bg-sky-600 hover:bg-sky-500 disabled:opacity-40 disabled:pointer-events-none text-white font-bold text-sm shadow transition mono">
            Call $100
          </button>
          <button id="btnBetRaise" type="button" class="flex-1 sm:flex-initial px-6 py-2.5 rounded-xl bg-amber-500 hover:bg-amber-400 disabled:opacity-40 disabled:pointer-events-none text-slate-950 font-extrabold text-sm shadow transition mono">
            Raise to $400
          </button>
        </div>

        <!-- Next Hand Button (Shown when hand finishes) -->
        <div id="nextHandRow" class="hidden items-center gap-2">
          <button id="btnNextHand" type="button" class="px-6 py-2.5 rounded-xl bg-emerald-500 hover:bg-emerald-400 text-slate-950 font-extrabold text-sm shadow-lg transition animate-bounce">
            ▶ Deal Next Hand
          </button>
        </div>

        <!-- Quick Sizing Shortcuts -->
        <div id="shortcutRow" class="flex flex-wrap items-center gap-1.5">
          <button id="btnSizeMin" type="button" class="px-2.5 py-1.5 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-600 text-xs font-semibold text-slate-200 transition">Min Raise</button>
          <button id="btnSizeHalf" type="button" class="px-2.5 py-1.5 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-600 text-xs font-semibold text-slate-200 transition">1/2 Pot</button>
          <button id="btnSizePot" type="button" class="px-2.5 py-1.5 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-600 text-xs font-semibold text-slate-200 transition">Pot</button>
          <button id="btnSizeAllIn" type="button" class="px-3 py-1.5 rounded-lg bg-rose-900/90 hover:bg-rose-800 border border-rose-500/60 text-xs font-bold text-rose-100 transition">All-In</button>
        </div>
      </div>

      <!-- Slider Row -->
      <div id="sliderRow" class="flex items-center gap-3">
        <span class="text-xs text-slate-400 mono whitespace-nowrap">Size:</span>
        <input id="raiseSlider" type="range" min="400" max="20000" step="50" value="400" class="flex-1 h-2 rounded-lg cursor-pointer">
        <div class="px-3 py-1 rounded-lg bg-slate-950 border border-slate-700 text-amber-300 font-bold text-xs mono min-w-[92px] text-right" id="sliderValueLabel">
          $400
        </div>
      </div>
    </div>
  </section>

  <!-- Right: Toggleable Developer Debug & AI Telemetry HUD -->
  <aside id="devHudPanel" class="w-full lg:w-[405px] bg-slate-950/95 border border-slate-800 rounded-2xl p-3 flex flex-col gap-2 shadow-2xl">
    <div class="flex items-center justify-between border-b border-slate-800 pb-2">
      <div>
        <h2 class="text-xs font-bold uppercase tracking-wider text-amber-400">Developer AI Telemetry HUD</h2>
        <p class="text-[11px] text-slate-400">Preserved <span class="mono">poker.cpp</span> Weights + 7-Card Adapter</p>
      </div>
      <span id="hudStreetTag" class="px-2 py-0.5 rounded bg-slate-800 text-[11px] mono text-emerald-300">PREFLOP</span>
    </div>

    <!-- Equity & Pot Odds KPI Strip -->
    <div class="grid grid-cols-3 gap-2">
      <div class="bg-slate-900/90 border border-slate-800 rounded-xl p-2.5">
        <div class="text-[10px] uppercase text-slate-400">Hero Equity</div>
        <div id="hudHeroEquity" class="text-base font-extrabold text-emerald-400 mono mt-0.5">50.0%</div>
        <div id="hudEquitySub" class="text-[10px] text-slate-500">MC 600 rollouts</div>
      </div>
      <div class="bg-slate-900/90 border border-slate-800 rounded-xl p-2.5">
        <div class="text-[10px] uppercase text-slate-400">Pot Odds</div>
        <div id="hudPotOdds" class="text-base font-extrabold text-sky-400 mono mt-0.5">25.0%</div>
        <div id="hudCallCostSub" class="text-[10px] text-slate-500">To Call: $100</div>
      </div>
      <div class="bg-slate-900/90 border border-slate-800 rounded-xl p-2.5">
        <div class="text-[10px] uppercase text-slate-400">Hero BB/100</div>
        <div id="hudBbPer100" class="text-base font-extrabold text-amber-300 mono mt-0.5">0.0</div>
        <div id="hudHandsCountSub" class="text-[10px] text-slate-500">0 hands</div>
      </div>
    </div>

    <!-- AI Internal Evaluation & Action Probability Distribution -->
    <div class="bg-slate-900/85 border border-slate-800 rounded-xl p-3 flex flex-col gap-2">
      <div class="flex items-center justify-between">
        <span class="text-xs font-semibold text-slate-200">AI Best 5-Card &amp; Internal Eval</span>
        <span id="hudAiCatBadge" class="text-[11px] px-2 py-0.5 rounded bg-indigo-950 border border-indigo-600/50 text-indigo-200 mono">ONE_PAIR</span>
      </div>
      <div id="hudAiBestFiveText" class="text-xs text-amber-200/90 mono">Hidden (Toggle "AI Cards" or reach Showdown)</div>

      <div class="grid grid-cols-3 gap-1.5 text-[11px] mono bg-slate-950/80 p-2 rounded-lg border border-slate-800/80">
        <div><span class="text-slate-500">ai ratio:</span> <span id="hudAiRatio" class="text-emerald-300 font-semibold">0.184</span></div>
        <div><span class="text-slate-500">E[bet]:</span> <span id="hudAiMeanBet" class="text-amber-300 font-semibold">$1,840</span></div>
        <div><span class="text-slate-500">rank%:</span> <span id="hudAiRankPct" class="text-sky-300 font-semibold">top 42%</span></div>
      </div>

      <!-- Action Selection Probabilities -->
      <div class="space-y-1.5 mt-0.5">
        <div class="text-[11px] text-slate-400 flex justify-between">
          <span>AI Action Probabilities (Facing Current Bet)</span>
          <span class="mono text-[10px] text-slate-500">u ~ U(0.5, 1.5)</span>
        </div>
        <div class="flex items-center gap-2 text-xs">
          <span class="w-16 text-rose-300 font-medium">Fold</span>
          <div class="flex-1 h-2 bg-slate-800 rounded-full overflow-hidden"><div id="barProbFold" class="h-full bg-rose-500" style="width:20%"></div></div>
          <span id="txtProbFold" class="w-11 text-right mono text-[11px]">20.0%</span>
        </div>
        <div class="flex items-center gap-2 text-xs">
          <span class="w-16 text-sky-300 font-medium">Check/Call</span>
          <div class="flex-1 h-2 bg-slate-800 rounded-full overflow-hidden"><div id="barProbCall" class="h-full bg-sky-500" style="width:55%"></div></div>
          <span id="txtProbCall" class="w-11 text-right mono text-[11px]">55.0%</span>
        </div>
        <div class="flex items-center gap-2 text-xs">
          <span class="w-16 text-amber-300 font-medium">Bet/Raise</span>
          <div class="flex-1 h-2 bg-slate-800 rounded-full overflow-hidden"><div id="barProbRaise" class="h-full bg-amber-400" style="width:25%"></div></div>
          <span id="txtProbRaise" class="w-11 text-right mono text-[11px]">25.0%</span>
        </div>
      </div>
    </div>

    <!-- Real-time Stack & BB/100 Canvas Graph -->
    <div class="bg-slate-900/85 border border-slate-800 rounded-xl p-2.5 flex flex-col gap-1.5">
      <div class="flex items-center justify-between text-xs">
        <span class="font-semibold text-slate-200">Stack &amp; BB/100 Trajectory</span>
        <div class="flex items-center gap-2 text-[10px] mono">
          <span class="text-emerald-400">● Net Chips</span>
          <span class="text-amber-300">● BB/100</span>
        </div>
      </div>
      <div class="relative h-24 w-full">
        <canvas id="perfChartCanvas" class="w-full h-full block"></canvas>
      </div>
    </div>

    <!-- Original poker.cpp Hill-Climbing Weight Trainer & Fast Auto Self-Play Benchmark -->
    <div class="bg-slate-900/85 border border-slate-800 rounded-xl p-2.5 flex flex-col gap-2">
      <div class="flex items-center justify-between">
        <span class="text-xs font-semibold text-slate-200">Hill-Climbing Trainer &amp; Benchmark</span>
        <span id="trainStatusBadge" class="text-[10px] mono text-emerald-400">Ready</span>
      </div>
      <div class="grid grid-cols-2 gap-2">
        <button id="btnTrainWeights" type="button" class="px-2.5 py-1.5 rounded-lg bg-indigo-600 hover:bg-indigo-500 text-white text-xs font-semibold transition">
          ⚡ Train AI (2,000 iter)
        </button>
        <button id="btnAutoBench" type="button" class="px-2.5 py-1.5 rounded-lg bg-emerald-700 hover:bg-emerald-600 text-white text-xs font-semibold transition">
          ⏩ Auto-Play 100 Hands
        </button>
      </div>

      <!-- Live Weight Table (bed[h] & led[h]) -->
      <div class="max-h-24 overflow-y-auto rounded-lg border border-slate-800 bg-slate-950/90 p-1.5">
        <table class="w-full text-[10px] mono text-left">
          <thead>
            <tr class="text-slate-400 border-b border-slate-800">
              <th class="py-0.5 px-1">Category</th>
              <th class="py-0.5 px-1 text-right">bed[h]</th>
              <th class="py-0.5 px-1 text-right">led[h]</th>
              <th class="py-0.5 px-1 text-right">Weight%</th>
            </tr>
          </thead>
          <tbody id="weightsTableBody"></tbody>
        </table>
      </div>
    </div>

    <!-- Action Log -->
    <div id="actionLogBox" class="bg-slate-950 border border-slate-800 rounded-xl p-2 text-[11px] mono text-slate-300 h-16 overflow-y-auto space-y-0.5"></div>
  </aside>

</main>

<script>
(function() {
  "use strict";

  // ============================================================================
  // 1. Original poker.cpp Parameters, Weights, and Learning Equations (Preserved!)
  // ============================================================================
  const PRO = [17.4, 61.2, 84.7, 89.5, 94.1, 97.1, 99.7, 99.87, 99.901];
  const PATTERN = [23294460, 58627800, 31433400, 6461620, 6180020, 4047644, 3473184, 224848, 41584];
  const TYPE_NAMES = [
    "HIGH_CARD", "ONE_PAIR", "TWO_PAIR", "THREE_CARD",
    "STRAIGHT", "FLUSH", "FULL_HOUSE", "FOUR_CARD", "STRAIGHT_FLUSH"
  ];

  let prev_looked = [153, 332, 189, 40, 25, 18, 17, 1, 1];
  const sum_bet   = [53177, 268171, 256026, 53878, 37735, 16679, 26441, 3000, 5000];
  let bed         = [53177, 268171, 256026, 53878, 37735, 16679, 26441, 3000, 5000];
  let led         = [153, 332, 189, 40, 25, 18, 17, 1, 1];
  let enemy_sum_bet = [0, 0, 0, 0, 0, 0, 0, 0, 0];
  let enemy_looked  = [0, 0, 0, 0, 0, 0, 0, 0, 0];

  function rndInt(mini, maxi) {
    return Math.floor(Math.random() * (maxi - mini + 1)) + mini;
  }
  function d_rnd() {
    return Math.random() * 100.0;
  }

  // ============================================================================
  // 2. Synthesized Casino Sound Effects (Web Audio API, Zero External Files)
  // ============================================================================
  let audioCtx = null;
  let soundEnabled = true;

  function ensureAudio() {
    if (!soundEnabled) return null;
    if (!audioCtx) {
      const AC = window.AudioContext || window.webkitAudioContext;
      if (AC) audioCtx = new AC();
    }
    if (audioCtx && audioCtx.state === "suspended") {
      audioCtx.resume().catch(function() {});
    }
    return audioCtx;
  }

  function playSfx(kind) {
    const ctx = ensureAudio();
    if (!ctx) return;
    const now = ctx.currentTime;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.connect(gain);
    gain.connect(ctx.destination);

    if (kind === "card") {
      osc.type = "triangle";
      osc.frequency.setValueAtTime(520, now);
      osc.frequency.exponentialRampToValueAtTime(180, now + 0.055);
      gain.gain.setValueAtTime(0.08, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.06);
      osc.start(now);
      osc.stop(now + 0.065);
    } else if (kind === "chip") {
      osc.type = "sine";
      osc.frequency.setValueAtTime(1480, now);
      osc.frequency.setValueAtTime(2120, now + 0.025);
      gain.gain.setValueAtTime(0.07, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.09);
      osc.start(now);
      osc.stop(now + 0.095);
    } else if (kind === "fold") {
      osc.type = "sine";
      osc.frequency.setValueAtTime(240, now);
      osc.frequency.exponentialRampToValueAtTime(110, now + 0.11);
      gain.gain.setValueAtTime(0.07, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.12);
      osc.start(now);
      osc.stop(now + 0.125);
    } else if (kind === "win") {
      osc.type = "triangle";
      osc.frequency.setValueAtTime(523.25, now);
      osc.frequency.setValueAtTime(659.25, now + 0.08);
      osc.frequency.setValueAtTime(783.99, now + 0.16);
      gain.gain.setValueAtTime(0.09, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.34);
      osc.start(now);
      osc.stop(now + 0.35);
    }
  }

  // ============================================================================
  // 3. Fast & Exact 7-Card Evaluator (All 21 = 7C5 Combinations + Kicker Tie-Break)
  // ============================================================================
  const RANK_CHARS = ["2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"];
  const RANK_WORDS_SING = ["Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Ten", "Jack", "Queen", "King", "Ace"];
  const RANK_WORDS_PLUR = ["Twos", "Threes", "Fours", "Fives", "Sixes", "Sevens", "Eights", "Nines", "Tens", "Jacks", "Queens", "Kings", "Aces"];
  const SUIT_SYMBOLS = ["♠", "♥", "♦", "♣"];
  const SUIT_COLORS  = ["#0f172a", "#dc2626", "#2563eb", "#15803d"]; // Crisp 4-color/classic casino high-visibility palette

  function cardRank(c) { return c >> 2; }   // 0..12 (2..A)
  function cardSuit(c) { return c & 3; }    // 0..3
  function cardLabel(c) { return RANK_CHARS[cardRank(c)] + SUIT_SYMBOLS[cardSuit(c)]; }

  // Evaluates exactly 5 cards -> { cat: 0..8, score: int32, ranksOrdered: [...] }
  function eval5Cards(c0, c1, c2, c3, c4) {
    const s0 = c0 & 3, s1 = c1 & 3, s2 = c2 & 3, s3 = c3 & 3, s4 = c4 & 3;
    const isFlush = (s0 === s1 && s1 === s2 && s2 === s3 && s3 === s4);

    const cnt = new Int8Array(13);
    cnt[c0 >> 2]++; cnt[c1 >> 2]++; cnt[c2 >> 2]++; cnt[c3 >> 2]++; cnt[c4 >> 2]++;

    let uniqueMask = 0;
    for (let r = 0; r < 13; r++) {
      if (cnt[r] > 0) uniqueMask |= (1 << r);
    }

    // Check Straight (including A-2-3-4-5 wheel = 0x100F)
    let isStraight = false;
    let straightHigh = -1;
    if (uniqueMask === 0x100F) {
      isStraight = true;
      straightHigh = 3; // 5-high straight
    } else {
      for (let hi = 12; hi >= 4; hi--) {
        const winMask = 0x1F << (hi - 4);
        if ((uniqueMask & winMask) === winMask) {
          isStraight = true;
          straightHigh = hi;
          break;
        }
      }
    }

    if (isStraight && isFlush) {
      return { cat: 8, score: (8 << 20) | (straightHigh << 16), primary: straightHigh, secondary: -1 };
    }

    // Sort present ranks by (count desc, rank desc)
    const groups = [];
    for (let r = 12; r >= 0; r--) {
      if (cnt[r] > 0) groups.push((cnt[r] << 4) | r);
    }
    groups.sort(function(a, b) { return b - a; });

    const g0c = groups[0] >> 4, g0r = groups[0] & 15;
    const g1c = groups.length > 1 ? (groups[1] >> 4) : 0;
    const g1r = groups.length > 1 ? (groups[1] & 15) : 0;

    let cat = 0;
    if (g0c === 4) cat = 7;
    else if (g0c === 3 && g1c === 2) cat = 6;
    else if (isFlush) cat = 5;
    else if (isStraight) {
      return { cat: 4, score: (4 << 20) | (straightHigh << 16), primary: straightHigh, secondary: -1 };
    }
    else if (g0c === 3) cat = 3;
    else if (g0c === 2 && g1c === 2) cat = 2;
    else if (g0c === 2) cat = 1;
    else cat = 0;

    let packed = 0;
    let shift = 16;
    for (let i = 0; i < groups.length; i++) {
      const c = groups[i] >> 4;
      const r = groups[i] & 15;
      for (let k = 0; k < c; k++) {
        if (shift >= 0) {
          packed |= (r << shift);
          shift -= 4;
        }
      }
    }
    return { cat: cat, score: (cat << 20) | packed, primary: g0r, secondary: g1r };
  }

  function formatHandDescription(ev) {
    switch (ev.cat) {
      case 8:
        return ev.primary === 12 ? "Royal Flush" : ("Straight Flush, " + RANK_WORDS_SING[ev.primary] + " High");
      case 7:
        return "Four of a Kind, " + RANK_WORDS_PLUR[ev.primary];
      case 6:
        return "Full House, " + RANK_WORDS_PLUR[ev.primary] + " full of " + RANK_WORDS_PLUR[ev.secondary];
      case 5:
        return "Flush, " + RANK_WORDS_SING[ev.primary] + " High";
      case 4:
        return "Straight, " + RANK_WORDS_SING[ev.primary] + " High";
      case 3:
        return "Three of a Kind, " + RANK_WORDS_PLUR[ev.primary];
      case 2:
        return "Two Pair, " + RANK_WORDS_PLUR[ev.primary] + " and " + RANK_WORDS_PLUR[ev.secondary];
      case 1:
        return "One Pair of " + RANK_WORDS_PLUR[ev.primary];
      default:
        return "High Card, " + RANK_WORDS_SING[ev.primary];
    }
  }

  // Evaluates 5, 6, or 7 cards across all C(n, 5) combinations (up to 21 combos)
  function evaluateBestHand(cards) {
    const n = cards.length;
    if (n < 5) {
      // Preflop 2-card preview description
      const r0 = cardRank(cards[0]), r1 = cardRank(cards[1]);
      const hi = Math.max(r0, r1), lo = Math.min(r0, r1);
      if (r0 === r1) {
        return {
          cat: 1,
          score: (1 << 20) | (hi << 16),
          bestFive: cards.slice(),
          desc: "Pocket Pair of " + RANK_WORDS_PLUR[hi],
          rankPct: Math.max(1.0, ((12 - hi) / 12.0) * 85.0)
        };
      }
      const suited = cardSuit(cards[0]) === cardSuit(cards[1]) ? " Suited" : " Offsuit";
      return {
        cat: 0,
        score: (hi << 16) | (lo << 12),
        bestFive: cards.slice(),
        desc: RANK_WORDS_SING[hi] + "-" + RANK_WORDS_SING[lo] + suited,
        rankPct: Math.max(2.0, 100.0 - ((hi * 13 + lo) / 168.0) * 95.0)
      };
    }

    let bestEv = null;
    let bestCombo = null;
    for (let a = 0; a < n - 4; a++) {
      for (let b = a + 1; b < n - 3; b++) {
        for (let c = b + 1; c < n - 2; c++) {
          for (let d = c + 1; d < n - 1; d++) {
            for (let e = d + 1; e < n; e++) {
              const ev = eval5Cards(cards[a], cards[b], cards[c], cards[d], cards[e]);
              if (!bestEv || ev.score > bestEv.score) {
                bestEv = ev;
                bestCombo = [cards[a], cards[b], cards[c], cards[d], cards[e]];
              }
            }
          }
        }
      }
    }
    const subRank = bestEv.score & 0xFFFFF;
    const rankPct = Math.max(0.1, Math.min(99.9, 100.0 * (1.0 - subRank / 0xCCCCC)));
    return {
      cat: bestEv.cat,
      score: bestEv.score,
      bestFive: bestCombo,
      desc: formatHandDescription(bestEv),
      rankPct: rankPct
    };
  }

  // ============================================================================
  // 4. Lightweight 7-Card Adapter Layer Connecting Hold'em State -> poker.cpp AI
  // ============================================================================
  function adaptHoldemHandToPokerCpp(holeCards, boardCards) {
    const all = holeCards.concat(boardCards);
    if (all.length >= 5) {
      const ev = evaluateBestHand(all);
      return { cat: ev.cat, rankPct: ev.rankPct, bestFive: ev.bestFive, desc: ev.desc };
    }
    // Preflop (2 hole cards): Project 2-card starting strength percentile onto poker.cpp's pro[0..8] thresholds!
    const r0 = cardRank(holeCards[0]), r1 = cardRank(holeCards[1]);
    const hi = Math.max(r0, r1), lo = Math.min(r0, r1);
    const suited = cardSuit(holeCards[0]) === cardSuit(holeCards[1]);
    const gap = hi - lo;

    let strengthPct = 0.0; // 0..100
    if (r0 === r1) {
      // Pocket Pairs: 22 (~52%) up to AA (~85% -> top percentile 92%)
      strengthPct = 56.0 + (hi / 12.0) * 34.5;
    } else {
      strengthPct = 10.0 + (hi * 3.8) + (lo * 2.1) + (suited ? 6.5 : 0.0) - Math.min(gap, 4) * 1.8;
    }
    strengthPct = Math.max(1.0, Math.min(91.5, strengthPct));

    let effCat = 0;
    for (let j = 0; j < 8; j++) {
      if (PRO[j] < strengthPct && strengthPct <= PRO[j + 1]) {
        effCat = j + 1;
        break;
      }
    }
    const preEv = evaluateBestHand(holeCards);
    return {
      cat: effCat,
      rankPct: preEv.rankPct,
      bestFive: holeCards.slice(),
      desc: preEv.desc + " → " + TYPE_NAMES[effCat]
    };
  }

  // Compute exact AI telemetry & analytical action probabilities from poker.cpp equations
  function computePokerCppAiDecision(cat, money, myCurrentBet, opponentBet, minRaiseTo, weightsBed, weightsLed) {
    let div = 1.0;
    for (let h = 0; h < 9; h++) {
      div += weightsBed[h] / (weightsLed[h] + 1.0);
    }
    const ai = (weightsBed[cat] / (weightsLed[cat] + 1.0)) / div;
    const baseScale = money * ai / 2.0; // cpubet = floor(baseScale * (0.5 + u)), u in [0, 1]

    // Analytical probabilities for HUD before sampling random u
    let pFold = 0.0, pCall = 0.0, pRaise = 0.0;
    const canCheckFree = (opponentBet <= myCurrentBet);

    if (cat >= 3) {
      pRaise = 1.0;
    } else {
      const allInOverride = (cat === 2) ? 0.10 : 0.0;
      const remMass = 1.0 - allInOverride;

      // Range of cpubet for u in [0, 1] is [0.5 * baseScale, 1.5 * baseScale]
      function fracBelow(thresh) {
        if (baseScale <= 1e-9) return thresh > 0 ? 1.0 : 0.0;
        const uCrit = (thresh / baseScale) - 0.5;
        return Math.max(0.0, Math.min(1.0, uCrit));
      }

      const fBelowCall = canCheckFree ? 0.0 : fracBelow(Math.min(money, opponentBet));
      const effRaiseThresh = Math.min(money, minRaiseTo);
      const fBelowRaise = Math.max(fBelowCall, fracBelow(effRaiseThresh));

      pFold = remMass * fBelowCall;
      pCall = remMass * (fBelowRaise - fBelowCall);
      pRaise = allInOverride + remMass * (1.0 - fBelowRaise);
    }

    // Exact stochastic sample per poker.cpp lines 259-272
    let cpubet = Math.floor(money * ai * (0.5 + (d_rnd() / 100.0)) / 2.0);
    if (cat >= 2) {
      if (cat === 2) {
        if (rndInt(1, 100) <= 10) cpubet = money;
      } else {
        cpubet = money;
      }
    }
    if (cpubet > money) cpubet = money;

    return {
      aiRatio: ai,
      meanBet: Math.round(baseScale * 1.0),
      sampledBet: cpubet,
      pFold: pFold * 100.0,
      pCall: pCall * 100.0,
      pRaise: pRaise * 100.0
    };
  }

  // Exact poker.cpp self_battle() for Hill-Climbing Weight Optimization (lines 310-396)
  function runSingleSelfBattle(candLooked) {
    let mychip = 20000, enemychip = 20000, D = 0;
    const sb = 100, bb = 200;
    // Use observed human profile if enough samples exist, else baseline bed/led
    const obsTotal = enemy_looked.reduce(function(a, b) { return a + b; }, 0);
    const oppBetArr = obsTotal >= 5 ? enemy_sum_bet : bed;
    const oppLookArr = obsTotal >= 5 ? enemy_looked : led;

    for (let step = 0; step < 300; step++) {
      if (mychip <= 0) return 0;
      if (enemychip <= 0) return 1;

      const deal1 = d_rnd(), deal2 = d_rnd();
      let mycard = 0, cpucard = 0;
      for (let j = 0; j < 8; j++) {
        if (PRO[j] < deal1 && deal1 <= PRO[j + 1]) { mycard = j + 1; break; }
      }
      for (let j = 0; j < 8; j++) {
        if (PRO[j] < deal2 && deal2 <= PRO[j + 1]) { cpucard = j + 1; break; }
      }
      const myrank = (PATTERN[mycard] - rndInt(1, PATTERN[mycard])) * 100.0 / PATTERN[mycard];
      const cpurank = (PATTERN[cpucard] - rndInt(1, PATTERN[cpucard])) * 100.0 / PATTERN[cpucard];

      let mybet = (D === 0) ? Math.min(mychip, sb) : Math.min(mychip, bb);
      let enemybet = (D === 0) ? Math.min(enemychip, bb) : Math.min(enemychip, sb);
      mychip -= mybet;
      enemychip -= enemybet;
      let pot = mybet + enemybet;
      let turn = D;

      for (let f = 0; f < 12; f++) {
        if (turn === 0) {
          let div = 1.0;
          for (let h = 0; h < 9; h++) div += sum_bet[h] / (candLooked[h] + 1.0);
          const money = mychip + mybet;
          const ai = (sum_bet[mycard] / (candLooked[mycard] + 1.0)) / div;
          let mbet = Math.floor(money * ai * (0.5 + d_rnd() / 100.0) / 2.0);
          if (mycard >= 2) {
            if (mycard === 2) { if (rndInt(1, 100) <= 10) mbet = money; }
            else mbet = money;
          }
          if (mbet > money) mbet = money;

          if (mbet < enemybet || mbet < mybet) {
            enemychip += pot;
            break;
          }
          mychip -= (mbet - mybet);
          pot += (mbet - mybet);
          mybet = mbet;
          turn = 1;
          if (mybet === enemybet || mychip === 0 || enemychip === 0) {
            if (mycard > cpucard || (mycard === cpucard && myrank < cpurank)) mychip += pot;
            else if (mycard === cpucard && myrank === cpurank) { mychip += Math.floor(pot / 2); enemychip += pot - Math.floor(pot / 2); }
            else enemychip += pot;
            break;
          }
        } else {
          let div = 1.0;
          for (let h = 0; h < 9; h++) div += oppBetArr[h] / (oppLookArr[h] + 1.0);
          const money = enemychip + enemybet;
          const ai = (oppBetArr[cpucard] / (oppLookArr[cpucard] + 1.0)) / div;
          let cbet = Math.floor(money * ai * (0.5 + d_rnd() / 100.0) / 2.0);
          if (cpucard >= 2) {
            if (cpucard === 2) { if (rndInt(1, 100) <= 10) cbet = money; }
            else cbet = money;
          }
          if (cbet > money) cbet = money;

          if (cbet < mybet || cbet < enemybet) {
            mychip += pot;
            break;
          }
          enemychip -= (cbet - enemybet);
          pot += (cbet - enemybet);
          enemybet = cbet;
          turn = 0;
          if (enemybet === mybet || mychip === 0 || enemychip === 0) {
            if (mycard > cpucard || (mycard === cpucard && myrank < cpurank)) mychip += pot;
            else if (mycard === cpucard && myrank === cpurank) { mychip += Math.floor(pot / 2); enemychip += pot - Math.floor(pot / 2); }
            else enemychip += pot;
            break;
          }
        }
      }
      D = 1 - D;
    }
    return mychip >= enemychip ? 1 : 0;
  }

  function trainHillClimbing(iterations) {
    let improved = 0;
    for (let i = 0; i < iterations; i++) {
      const looked = prev_looked.slice();
      for (let j = 0; j < 9; j++) {
        const low = looked[j] < 0.1 ? 0 : -1;
        looked[j] += rndInt(low, 1);
      }
      let win = 0;
      for (let g = 0; g < 100; g++) {
        win += runSingleSelfBattle(looked);
      }
      if (win > 50) {
        prev_looked = looked.slice();
        led = prev_looked.slice();
        improved++;
      }
    }
    return improved;
  }

  // ============================================================================
  // 5. Monte Carlo Equity Calculator (Real-Time Hero Win% & Tie%)
  // ============================================================================
  function computeMonteCarloEquity(heroHole, cpuHole, boardCards, useKnownCpuHole, numRollouts) {
    if (heroHole.length < 2) return 50.0;
    const used = new Uint8Array(52);
    heroHole.forEach(function(c) { used[c] = 1; });
    boardCards.forEach(function(c) { used[c] = 1; });
    if (useKnownCpuHole && cpuHole.length === 2) {
      used[cpuHole[0]] = 1;
      used[cpuHole[1]] = 1;
    }

    const remDeck = [];
    for (let c = 0; c < 52; c++) {
      if (!used[c]) remDeck.push(c);
    }

    const needBoard = 5 - boardCards.length;
    const needTotal = needBoard + (useKnownCpuHole ? 0 : 2);
    if (needTotal === 0) {
      const hEv = evaluateBestHand(heroHole.concat(boardCards));
      const cEv = evaluateBestHand(cpuHole.concat(boardCards));
      if (hEv.score > cEv.score) return 100.0;
      if (hEv.score === cEv.score) return 50.0;
      return 0.0;
    }

    let equitySum = 0.0;
    const N = remDeck.length;
    for (let it = 0; it < numRollouts; it++) {
      // Partial Fisher-Yates for needTotal cards
      for (let k = 0; k < needTotal; k++) {
        const sw = k + Math.floor(Math.random() * (N - k));
        const tmp = remDeck[k];
        remDeck[k] = remDeck[sw];
        remDeck[sw] = tmp;
      }
      const simBoard = boardCards.concat(remDeck.slice(0, needBoard));
      const simCpu = useKnownCpuHole ? cpuHole : [remDeck[needBoard], remDeck[needBoard + 1]];
      const hEv = evaluateBestHand(heroHole.concat(simBoard));
      const cEv = evaluateBestHand(simCpu.concat(simBoard));
      if (hEv.score > cEv.score) equitySum += 1.0;
      else if (hEv.score === cEv.score) equitySum += 0.5;
    }
    return (equitySum / numRollouts) * 100.0;
  }

  // ============================================================================
  // 6. Full 4-Street Heads-Up No-Limit Texas Hold'em State Machine
  // ============================================================================
  const SB_AMOUNT = 100;
  const BB_AMOUNT = 200;
  const STARTING_STACK = 20000;

  const state = {
    handNumber: 0,
    dealer: 1, // toggled to 0 on first deal -> Hand #1 Hero is Dealer (SB)
    street: 0, // 0=Preflop, 1=Flop, 2=Turn, 3=River, 4=Showdown/Ended
    deck: [],
    deckPos: 0,
    heroStack: STARTING_STACK,
    cpuStack: STARTING_STACK,
    heroStreetBet: 0,
    cpuStreetBet: 0,
    heroHandInvested: 0,
    cpuHandInvested: 0,
    pot: 0,
    lastFullRaise: BB_AMOUNT,
    actor: 0, // 0=Hero, 1=CPU, -1=None (hand over / runout)
    actionsThisStreet: 0,
    heroHole: [],
    cpuHole: [],
    board: [],
    handEnded: false,
    revealCpuCards: false,
    openCardsDebug: false,
    hudVisible: true,
    winnerBannerTitle: "",
    winnerBannerSub: "",
    winningCardSet: new Set(),
    lastCpuBubble: "Ready",
    lastAiTelemetry: {
      cat: 0, desc: "-", aiRatio: 0, meanBet: 0, rankPct: 50, pFold: 0, pCall: 100, pRaise: 0
    },
    heroEquity: 50.0,
    // Session Analytics (BB/100 & Net Chips)
    handsCompleted: 0,
    cumulativeNetChips: 0,
    handStartHeroTotal: STARTING_STACK,
    historyNetChips: [0],
    historyBb100: [0],
    aiTimer: null,
    isBenchmarking: false
  };

  function logEvent(msg) {
    const box = document.getElementById("actionLogBox");
    if (!box) return;
    const row = document.createElement("div");
    row.textContent = msg;
    box.appendChild(row);
    while (box.childNodes.length > 80) box.removeChild(box.firstChild);
    box.scrollTop = box.scrollHeight;
  }

  function buildShuffledDeck() {
    const d = [];
    for (let i = 0; i < 52; i++) d.push(i);
    for (let i = 51; i > 0; i--) {
      const j = Math.floor(Math.random() * (i + 1));
      const t = d[i]; d[i] = d[j]; d[j] = t;
    }
    return d;
  }

  function startNewHand(silentMode) {
    if (state.aiTimer) { clearTimeout(state.aiTimer); state.aiTimer = null; }

    // If a hand was in progress (e.g. launching benchmark mid-hand), return uncommitted pot investments first
    if (!state.handEnded && state.handNumber > 0 && state.pot > 0) {
      state.heroStack += state.heroHandInvested;
      state.cpuStack += state.cpuHandInvested;
      state.pot = 0;
      state.heroStreetBet = 0;
      state.cpuStreetBet = 0;
      state.heroHandInvested = 0;
      state.cpuHandInvested = 0;
    }

    // Auto-rebuy if anyone busted on previous hand
    if (state.heroStack <= 0 || state.cpuStack <= 0) {
      state.heroStack = STARTING_STACK;
      state.cpuStack = STARTING_STACK;
      if (!silentMode) logEvent("↺ Match stacks replenished to $20,000 each.");
    }

    state.handNumber++;
    state.dealer = 1 - state.dealer; // Alternate Button (SB) and BB every hand
    state.street = 0;
    state.deck = buildShuffledDeck();
    state.deckPos = 0;
    state.board = [];
    state.heroHole = [state.deck[state.deckPos++], state.deck[state.deckPos++]];
    state.cpuHole  = [state.deck[state.deckPos++], state.deck[state.deckPos++]];
    state.handEnded = false;
    state.revealCpuCards = false;
    state.winnerBannerTitle = "";
    state.winnerBannerSub = "";
    state.winningCardSet = new Set();
    state.handStartHeroTotal = state.heroStack;

    // Post Forced Blinds: In Heads-Up, Dealer = SB (100), Non-Dealer = BB (200)
    if (state.dealer === 0) {
      const hBlind = Math.min(state.heroStack, SB_AMOUNT);
      const cBlind = Math.min(state.cpuStack, BB_AMOUNT);
      state.heroStack -= hBlind;
      state.cpuStack -= cBlind;
      state.heroStreetBet = hBlind;
      state.cpuStreetBet = cBlind;
      state.lastCpuBubble = "Posted BB $" + cBlind;
    } else {
      const cBlind = Math.min(state.cpuStack, SB_AMOUNT);
      const hBlind = Math.min(state.heroStack, BB_AMOUNT);
      state.cpuStack -= cBlind;
      state.heroStack -= hBlind;
      state.cpuStreetBet = cBlind;
      state.heroStreetBet = hBlind;
      state.lastCpuBubble = "Posted SB $" + cBlind;
    }

    state.heroHandInvested = state.heroStreetBet;
    state.cpuHandInvested = state.cpuStreetBet;
    state.pot = state.heroStreetBet + state.cpuStreetBet;
    state.lastFullRaise = BB_AMOUNT;
    state.actionsThisStreet = 0;

    // Record human hand observation for poker.cpp opponent model
    const heroInitAdapt = adaptHoldemHandToPokerCpp(state.heroHole, []);
    enemy_looked[heroInitAdapt.cat]++;

    if (!silentMode) {
      playSfx("card");
      logEvent("─── Hand #" + state.handNumber + " (" + (state.dealer === 0 ? "You=SB/D" : "CPU=SB/D") + ") ───");
    }

    // Check immediate all-in on blinds
    if (state.heroStack === 0 || state.cpuStack === 0) {
      refundUncalledExcess(silentMode);
      runAllInShowdown(silentMode);
      return;
    }

    // Heads-Up Preflop: Dealer (SB) acts FIRST
    state.actor = state.dealer;
    refreshTelemetry(silentMode);
    if (!silentMode) renderAll(true);

    if (state.actor === 1 && !silentMode) {
      scheduleCpuTurn();
    }
  }

  function refundUncalledExcess(silentMode) {
    if (state.heroStreetBet > state.cpuStreetBet && state.cpuStack === 0) {
      const diff = state.heroStreetBet - state.cpuStreetBet;
      state.heroStreetBet -= diff;
      state.heroHandInvested -= diff;
      state.heroStack += diff;
      state.pot -= diff;
      if (!silentMode && diff > 0) logEvent("↩ Returned uncalled excess to You: $" + diff.toLocaleString());
    } else if (state.cpuStreetBet > state.heroStreetBet && state.heroStack === 0) {
      const diff = state.cpuStreetBet - state.heroStreetBet;
      state.cpuStreetBet -= diff;
      state.cpuHandInvested -= diff;
      state.cpuStack += diff;
      state.pot -= diff;
      if (!silentMode && diff > 0) logEvent("↩ Returned uncalled excess to CPU: $" + diff.toLocaleString());
    }
  }

  function computeBettingBounds(forPlayer) {
    const myStack = forPlayer === 0 ? state.heroStack : state.cpuStack;
    const myBet   = forPlayer === 0 ? state.heroStreetBet : state.cpuStreetBet;
    const oppBet  = forPlayer === 0 ? state.cpuStreetBet : state.heroStreetBet;
    const oppStack = forPlayer === 0 ? state.cpuStack : state.heroStack;

    const toCall = Math.max(0, oppBet - myBet);
    const myMaxTotal = myBet + myStack;
    const oppHasChips = oppStack > 0;
    const canRaise = oppHasChips && (myMaxTotal > oppBet) && (myStack > toCall);

    const rawMinTarget = oppBet === 0 ? BB_AMOUNT : (oppBet + state.lastFullRaise);
    const minRaiseTo = Math.min(myMaxTotal, Math.max(rawMinTarget, oppBet + BB_AMOUNT));

    return {
      toCall: Math.min(myStack, toCall),
      canCheck: toCall === 0,
      canRaise: canRaise,
      minRaiseTo: minRaiseTo,
      maxRaiseTo: myMaxTotal
    };
  }

  function applyAction(player, kind, targetTotal, silentMode) {
    if (state.handEnded || state.actor !== player) return;

    const isHero = (player === 0);
    const actorName = isHero ? "You" : "CPU";

    if (kind === "fold") {
      if (!silentMode) playSfx("fold");
      state.handEnded = true;
      state.actor = -1;
      if (isHero) {
        state.cpuStack += state.pot;
        state.winnerBannerTitle = "You Folded — CPU Wins $" + state.pot.toLocaleString();
        state.winnerBannerSub = "Hand ended on " + ["Preflop", "Flop", "Turn", "River"][state.street];
      } else {
        state.heroStack += state.pot;
        state.lastCpuBubble = "Fold";
        state.winnerBannerTitle = "CPU Folded — You Win $" + state.pot.toLocaleString() + "!";
        state.winnerBannerSub = "Opponent surrendered pot on " + ["Preflop", "Flop", "Turn", "River"][state.street];
      }
      state.pot = 0;
      state.heroStreetBet = 0;
      state.cpuStreetBet = 0;
      recordCompletedHandStats(silentMode);
      if (!silentMode) {
        logEvent(actorName + " folded.");
        renderAll(false);
      }
      return;
    }

    if (kind === "call") {
      const oppBet = isHero ? state.cpuStreetBet : state.heroStreetBet;
      const myBet  = isHero ? state.heroStreetBet : state.cpuStreetBet;
      const myStack = isHero ? state.heroStack : state.cpuStack;
      const diff = Math.min(myStack, Math.max(0, oppBet - myBet));

      if (isHero) {
        state.heroStack -= diff;
        state.heroStreetBet += diff;
        state.heroHandInvested += diff;
        if (diff > 0) {
          const hAd = adaptHoldemHandToPokerCpp(state.heroHole, state.board);
          enemy_sum_bet[hAd.cat] += state.heroStreetBet;
        }
      } else {
        state.cpuStack -= diff;
        state.cpuStreetBet += diff;
        state.cpuHandInvested += diff;
        state.lastCpuBubble = diff === 0 ? "Check" : ("Call $" + diff.toLocaleString());
      }
      state.pot += diff;
      state.actionsThisStreet++;
      refundUncalledExcess(silentMode);

      if (!silentMode) {
        playSfx(diff > 0 ? "chip" : "card");
        logEvent(actorName + (diff === 0 ? " checked." : (" called $" + diff + ".")));
      }

      // Check if betting round closes:
      // Preflop: if SB limps (actionsThisStreet === 1 and stacks > 0), BB still gets option!
      const anyoneAllIn = (state.heroStack === 0 || state.cpuStack === 0);
      if (anyoneAllIn) {
        runAllInShowdown(silentMode);
        return;
      }
      if (state.actionsThisStreet >= 2 && state.heroStreetBet === state.cpuStreetBet) {
        advanceStreet(silentMode);
        return;
      }

      state.actor = 1 - player;
      refreshTelemetry(silentMode);
      if (!silentMode) renderAll(false);
      if (state.actor === 1 && !silentMode) scheduleCpuTurn();
      return;
    }

    if (kind === "raise") {
      const bounds = computeBettingBounds(player);
      let clamped = Math.max(bounds.minRaiseTo, Math.min(bounds.maxRaiseTo, Math.floor(targetTotal)));
      const oppBet = isHero ? state.cpuStreetBet : state.heroStreetBet;
      const myBet  = isHero ? state.heroStreetBet : state.cpuStreetBet;
      const addChips = clamped - myBet;

      if (addChips <= 0) {
        applyAction(player, "call", 0, silentMode);
        return;
      }

      const raiseDelta = clamped - oppBet;
      if (raiseDelta >= state.lastFullRaise) {
        state.lastFullRaise = raiseDelta;
      }

      if (isHero) {
        state.heroStack -= addChips;
        state.heroStreetBet = clamped;
        state.heroHandInvested += addChips;
        const hAd = adaptHoldemHandToPokerCpp(state.heroHole, state.board);
        enemy_sum_bet[hAd.cat] += clamped;
      } else {
        state.cpuStack -= addChips;
        state.cpuStreetBet = clamped;
        state.cpuHandInvested += addChips;
        state.lastCpuBubble = (oppBet === 0 ? "Bet $" : "Raise to $") + clamped.toLocaleString();
      }
      state.pot += addChips;
      state.actionsThisStreet++;

      if (!silentMode) {
        playSfx("chip");
        logEvent(actorName + (oppBet === 0 ? " bet $" : " raised to $") + clamped + ".");
      }

      state.actor = 1 - player;
      refreshTelemetry(silentMode);
      if (!silentMode) renderAll(false);
      if (state.actor === 1 && !silentMode) scheduleCpuTurn();
    }
  }

  function advanceStreet(silentMode) {
    state.heroStreetBet = 0;
    state.cpuStreetBet = 0;
    state.lastFullRaise = BB_AMOUNT;
    state.actionsThisStreet = 0;

    if (state.street === 0) {
      state.street = 1;
      state.board.push(state.deck[state.deckPos++], state.deck[state.deckPos++], state.deck[state.deckPos++]);
      if (!silentMode) { playSfx("card"); logEvent("Flop: " + state.board.map(cardLabel).join(" ")); }
    } else if (state.street === 1) {
      state.street = 2;
      state.board.push(state.deck[state.deckPos++]);
      if (!silentMode) { playSfx("card"); logEvent("Turn: " + cardLabel(state.board[3])); }
    } else if (state.street === 2) {
      state.street = 3;
      state.board.push(state.deck[state.deckPos++]);
      if (!silentMode) { playSfx("card"); logEvent("River: " + cardLabel(state.board[4])); }
    } else {
      resolveShowdown(silentMode);
      return;
    }

    // Record human's updated made-hand observation on new street
    const hAd = adaptHoldemHandToPokerCpp(state.heroHole, state.board);
    enemy_looked[hAd.cat]++;

    // Postflop Heads-Up: Non-Dealer (BB, Out-of-Position) ALWAYS acts FIRST!
    state.actor = 1 - state.dealer;
    state.lastCpuBubble = "Checking board...";
    refreshTelemetry(silentMode);
    if (!silentMode) renderAll(true);
    if (state.actor === 1 && !silentMode) scheduleCpuTurn();
  }

  function runAllInShowdown(silentMode) {
    state.revealCpuCards = true;
    state.actor = -1;
    while (state.board.length < 5) {
      state.board.push(state.deck[state.deckPos++]);
    }
    state.street = 4;
    resolveShowdown(silentMode);
  }

  function resolveShowdown(silentMode) {
    state.street = 4;
    state.handEnded = true;
    state.revealCpuCards = true;
    state.actor = -1;

    const heroEv = evaluateBestHand(state.heroHole.concat(state.board));
    const cpuEv  = evaluateBestHand(state.cpuHole.concat(state.board));

    if (heroEv.score > cpuEv.score) {
      state.heroStack += state.pot;
      state.winningCardSet = new Set(heroEv.bestFive);
      state.winnerBannerTitle = "🏆 You Win $" + state.pot.toLocaleString() + " — " + heroEv.desc;
      state.winnerBannerSub = "Beat CPU's " + cpuEv.desc;
      if (!silentMode) playSfx("win");
    } else if (cpuEv.score > heroEv.score) {
      state.cpuStack += state.pot;
      state.winningCardSet = new Set(cpuEv.bestFive);
      state.winnerBannerTitle = "CPU Wins $" + state.pot.toLocaleString() + " — " + cpuEv.desc;
      state.winnerBannerSub = "Your best 5-card hand: " + heroEv.desc;
      if (!silentMode) playSfx("fold");
    } else {
      const half = Math.floor(state.pot / 2);
      const odd  = state.pot - half * 2;
      // Odd chip goes to Out-of-Position player (BB = 1 - dealer)
      if (1 - state.dealer === 0) {
        state.heroStack += half + odd;
        state.cpuStack += half;
      } else {
        state.cpuStack += half + odd;
        state.heroStack += half;
      }
      state.winningCardSet = new Set(heroEv.bestFive);
      state.winnerBannerTitle = "Split Pot ($" + state.pot.toLocaleString() + ") — " + heroEv.desc;
      state.winnerBannerSub = "Identical 5-card showdown rank";
      if (!silentMode) playSfx("chip");
    }

    if (!silentMode) {
      logEvent("Showdown: You [" + heroEv.desc + "] vs CPU [" + cpuEv.desc + "]");
    }
    state.pot = 0;
    state.heroStreetBet = 0;
    state.cpuStreetBet = 0;

    recordCompletedHandStats(silentMode);
    refreshTelemetry(silentMode);
    if (!silentMode) renderAll(true);
  }

  function recordCompletedHandStats(silentMode) {
    const delta = state.heroStack - state.handStartHeroTotal;
    state.handsCompleted++;
    state.cumulativeNetChips += delta;
    const bb100 = (state.cumulativeNetChips / BB_AMOUNT) * (100.0 / state.handsCompleted);
    state.historyNetChips.push(state.cumulativeNetChips);
    state.historyBb100.push(Number(bb100.toFixed(1)));
    if (state.historyNetChips.length > 200) {
      state.historyNetChips.shift();
      state.historyBb100.shift();
    }
    if (!silentMode) drawPerformanceChart();
  }

  function executeCpuTurn(silentMode) {
    if (state.handEnded || state.actor !== 1) return;

    const bounds = computeBettingBounds(1);
    const ad = adaptHoldemHandToPokerCpp(state.cpuHole, state.board);
    const effectiveMoney = Math.min(
      state.cpuStack + state.cpuStreetBet,
      state.heroStack + state.heroStreetBet
    );

    const dec = computePokerCppAiDecision(
      ad.cat,
      effectiveMoney,
      state.cpuStreetBet,
      state.heroStreetBet,
      bounds.minRaiseTo,
      bed,
      led
    );
    state.lastAiTelemetry = {
      cat: ad.cat,
      desc: ad.desc,
      bestFive: ad.bestFive,
      aiRatio: dec.aiRatio,
      meanBet: dec.meanBet,
      rankPct: ad.rankPct,
      pFold: dec.pFold,
      pCall: dec.pCall,
      pRaise: dec.pRaise
    };

    const cpubet = dec.sampledBet;
    if (bounds.canCheck) {
      if (bounds.canRaise && cpubet >= bounds.minRaiseTo) {
        applyAction(1, "raise", cpubet, silentMode);
      } else {
        applyAction(1, "call", 0, silentMode);
      }
    } else {
      if (cpubet < Math.min(effectiveMoney, state.heroStreetBet)) {
        applyAction(1, "fold", 0, silentMode);
      } else if (bounds.canRaise && cpubet >= bounds.minRaiseTo) {
        applyAction(1, "raise", cpubet, silentMode);
      } else {
        applyAction(1, "call", 0, silentMode);
      }
    }
  }

  function scheduleCpuTurn() {
    if (state.aiTimer) clearTimeout(state.aiTimer);
    state.aiTimer = setTimeout(function() {
      state.aiTimer = null;
      executeCpuTurn(false);
    }, 480);
  }

  function refreshTelemetry(silentMode) {
    if (silentMode) return;
    const ad = adaptHoldemHandToPokerCpp(state.cpuHole, state.board);
    const boundsCpu = computeBettingBounds(1);
    const effMoney = Math.min(state.cpuStack + state.cpuStreetBet, state.heroStack + state.heroStreetBet);
    const dec = computePokerCppAiDecision(
      ad.cat, effMoney, state.cpuStreetBet, state.heroStreetBet, boundsCpu.minRaiseTo, bed, led
    );
    state.lastAiTelemetry = {
      cat: ad.cat,
      desc: ad.desc,
      bestFive: ad.bestFive,
      aiRatio: dec.aiRatio,
      meanBet: dec.meanBet,
      rankPct: ad.rankPct,
      pFold: dec.pFold,
      pCall: dec.pCall,
      pRaise: dec.pRaise
    };
    const showKnown = state.openCardsDebug || state.revealCpuCards;
    state.heroEquity = computeMonteCarloEquity(state.heroHole, state.cpuHole, state.board, showKnown, 500);
  }

  // ============================================================================
  // 7. DOM Rendering & Canvas Charting
  // ============================================================================
  function createCardElement(cardId, faceUp, isBestFive, animateDeal, animateFlip) {
    const slot = document.createElement("div");
    slot.className = "card-slot";
    if (cardId === null || cardId === undefined) {
      const empty = document.createElement("div");
      empty.className = "card-empty";
      slot.appendChild(empty);
      return slot;
    }

    const card = document.createElement("div");
    card.className = "playing-card" + (animateDeal ? " deal-anim" : "") + (animateFlip ? " flip-anim" : "") + (isBestFive ? " best-five" : "");

    if (!faceUp) {
      const back = document.createElement("div");
      back.className = "card-face-back";
      back.innerHTML = '<span class="text-amber-300 font-bold text-lg">♠</span>';
      card.appendChild(back);
    } else {
      const r = cardRank(cardId);
      const s = cardSuit(cardId);
      const col = SUIT_COLORS[s];
      const front = document.createElement("div");
      front.className = "card-face-front";
      front.style.color = col;
      front.innerHTML =
        '<div class="leading-none font-extrabold text-xs sm:text-sm">' + RANK_CHARS[r] + '<div class="text-[11px]">' + SUIT_SYMBOLS[s] + '</div></div>' +
        '<div class="text-center text-xl sm:text-2xl leading-none">' + SUIT_SYMBOLS[s] + '</div>' +
        '<div class="leading-none font-extrabold text-xs sm:text-sm self-end rotate-180">' + RANK_CHARS[r] + '</div>';
      card.appendChild(front);
    }
    slot.appendChild(card);
    return slot;
  }

  function renderWeightsTable() {
    const tbody = document.getElementById("weightsTableBody");
    if (!tbody) return;
    let div = 1.0;
    for (let h = 0; h < 9; h++) div += bed[h] / (led[h] + 1.0);

    tbody.innerHTML = "";
    for (let h = 0; h < 9; h++) {
      const ratio = ((bed[h] / (led[h] + 1.0)) / div) * 100.0;
      const tr = document.createElement("tr");
      const activeCat = (state.openCardsDebug || state.revealCpuCards) && state.lastAiTelemetry.cat === h;
      tr.className = activeCat ? "bg-indigo-950/80 text-amber-200 font-bold" : "text-slate-300 border-b border-slate-900";
      tr.innerHTML =
        '<td class="py-0.5 px-1">' + TYPE_NAMES[h] + '</td>' +
        '<td class="py-0.5 px-1 text-right">' + Math.round(bed[h]).toLocaleString() + '</td>' +
        '<td class="py-0.5 px-1 text-right">' + Math.round(led[h]) + '</td>' +
        '<td class="py-0.5 px-1 text-right text-emerald-400">' + ratio.toFixed(1) + '%</td>';
      tbody.appendChild(tr);
    }
  }

  function drawPerformanceChart() {
    const canvas = document.getElementById("perfChartCanvas");
    if (!canvas) return;
    const rect = canvas.parentElement.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    const w = Math.max(220, Math.floor(rect.width));
    const h = Math.max(96, Math.floor(rect.height));
    canvas.width = w * dpr;
    canvas.height = h * dpr;
    const ctx = canvas.getContext("2d");
    ctx.scale(dpr, dpr);

    ctx.clearRect(0, 0, w, h);
    const padL = 42, padR = 38, padT = 10, padB = 18;
    const pw = w - padL - padR;
    const ph = h - padT - padB;

    // Zero baseline
    const netArr = state.historyNetChips;
    const bbArr  = state.historyBb100;
    let minNet = Math.min(-400, Math.min.apply(null, netArr));
    let maxNet = Math.max(400, Math.max.apply(null, netArr));
    if (maxNet === minNet) { maxNet += 200; minNet -= 200; }

    let minBb = Math.min(-50, Math.min.apply(null, bbArr));
    let maxBb = Math.max(50, Math.max.apply(null, bbArr));
    if (maxBb === minBb) { maxBb += 50; minBb -= 50; }

    const yZero = padT + ph * (maxNet / (maxNet - minNet));
    ctx.strokeStyle = "rgba(148, 163, 184, 0.25)";
    ctx.lineWidth = 1;
    ctx.setLineDash([3, 3]);
    ctx.beginPath();
    ctx.moveTo(padL, yZero);
    ctx.lineTo(padL + pw, yZero);
    ctx.stroke();
    ctx.setLineDash([]);

    // Draw Net Chips curve (Emerald)
    const n = netArr.length;
    ctx.strokeStyle = "#34d399";
    ctx.lineWidth = 2;
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const x = padL + (n === 1 ? 0 : (i / (n - 1)) * pw);
      const y = padT + ph * ((maxNet - netArr[i]) / (maxNet - minNet));
      if (i === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // Draw BB/100 curve (Gold)
    ctx.strokeStyle = "#fcd34d";
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    for (let i = 0; i < n; i++) {
      const x = padL + (n === 1 ? 0 : (i / (n - 1)) * pw);
      const y = padT + ph * ((maxBb - bbArr[i]) / (maxBb - minBb));
      if (i === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    }
    ctx.stroke();

    // Axis labels
    ctx.fillStyle = "#94a3b8";
    ctx.font = "10px JetBrains Mono, monospace";
    ctx.textAlign = "right";
    ctx.fillText((maxNet >= 0 ? "+" : "") + Math.round(maxNet), padL - 4, padT + 8);
    ctx.fillText(Math.round(minNet).toString(), padL - 4, padT + ph);

    ctx.textAlign = "left";
    ctx.fillStyle = "#fcd34d";
    ctx.fillText((bbArr[n - 1] >= 0 ? "+" : "") + bbArr[n - 1] + " BB", padL + pw + 4, padT + ph / 2);

    ctx.textAlign = "center";
    ctx.fillStyle = "#64748b";
    ctx.fillText("Hands: " + state.handsCompleted, padL + pw / 2, h - 3);
  }

  function renderAll(animateCards) {
    document.getElementById("hdrHandNum").textContent = "#" + state.handNumber;

    // Street badges
    for (let s = 0; s <= 4; s++) {
      const el = document.getElementById("stBadge" + s);
      if (s === state.street) {
        el.className = "px-2 py-0.5 rounded-full bg-amber-400 text-slate-950 font-extrabold";
      } else if (s < state.street) {
        el.className = "px-2 py-0.5 rounded-full text-emerald-300";
      } else {
        el.className = "px-2 py-0.5 rounded-full text-white/45";
      }
    }

    const statusPill = document.getElementById("turnStatusPill");
    if (state.handEnded) {
      statusPill.textContent = "Hand Complete";
      statusPill.className = "px-3 py-1 rounded-full bg-emerald-500/25 border border-emerald-400/50 text-emerald-200 text-xs font-bold";
    } else if (state.actor === 0) {
      statusPill.textContent = "Your Action";
      statusPill.className = "px-3 py-1 rounded-full bg-amber-400/25 border border-amber-300/60 text-amber-200 text-xs font-bold";
    } else {
      statusPill.textContent = "CPU Thinking...";
      statusPill.className = "px-3 py-1 rounded-full bg-indigo-500/25 border border-indigo-400/50 text-indigo-200 text-xs font-semibold animate-pulse";
    }

    // Dealer & Blinds
    const heroIsDealer = state.dealer === 0;
    document.getElementById("heroDealerPuck").classList.toggle("hidden", !heroIsDealer);
    document.getElementById("cpuDealerPuck").classList.toggle("hidden", heroIsDealer);
    document.getElementById("heroBlindTag").textContent = heroIsDealer ? "SB • BTN" : "BB";
    document.getElementById("cpuBlindTag").textContent  = heroIsDealer ? "BB" : "SB • BTN";

    // Stacks & Bets
    document.getElementById("heroStackText").textContent = "$" + state.heroStack.toLocaleString();
    document.getElementById("cpuStackText").textContent  = "$" + state.cpuStack.toLocaleString();
    const potEl = document.getElementById("potAmountText");
    const newPotStr = "$" + state.pot.toLocaleString();
    if (potEl.textContent !== newPotStr) {
      potEl.textContent = newPotStr;
      const pb = document.getElementById("potBanner");
      pb.classList.remove("chip-pulse");
      void pb.offsetWidth;
      pb.classList.add("chip-pulse");
    }

    document.getElementById("heroAllInBadge").classList.toggle("hidden", state.heroStack > 0 || state.handEnded);
    document.getElementById("cpuAllInBadge").classList.toggle("hidden", state.cpuStack > 0 || state.handEnded);

    const cpuBetBox = document.getElementById("cpuBetChipBox");
    cpuBetBox.classList.toggle("opacity-0", state.cpuStreetBet <= 0);
    document.getElementById("cpuStreetBetText").textContent = "$" + state.cpuStreetBet.toLocaleString();

    const heroBetBox = document.getElementById("heroBetChipBox");
    heroBetBox.classList.toggle("opacity-0", state.heroStreetBet <= 0);
    document.getElementById("heroStreetBetText").textContent = "$" + state.heroStreetBet.toLocaleString();

    document.getElementById("cpuActionBubble").textContent = state.lastCpuBubble;

    // Render Cards
    const showCpu = state.openCardsDebug || state.revealCpuCards;
    const cpuHoleEl = document.getElementById("cpuHoleContainer");
    cpuHoleEl.innerHTML = "";
    state.cpuHole.forEach(function(c) {
      cpuHoleEl.appendChild(createCardElement(c, showCpu, state.winningCardSet.has(c), animateCards && !state.handEnded, showCpu && state.handEnded));
    });

    const heroHoleEl = document.getElementById("heroHoleContainer");
    heroHoleEl.innerHTML = "";
    state.heroHole.forEach(function(c) {
      heroHoleEl.appendChild(createCardElement(c, true, state.winningCardSet.has(c), animateCards && state.street === 0, false));
    });

    const boardEl = document.getElementById("boardContainer");
    boardEl.innerHTML = "";
    for (let i = 0; i < 5; i++) {
      const c = i < state.board.length ? state.board[i] : null;
      const isNewStreetCard = animateCards && c !== null && (
        (state.street === 1 && i < 3) || (state.street === 2 && i === 3) || (state.street === 3 && i === 4) || state.street === 4
      );
      boardEl.appendChild(createCardElement(c, true, c !== null && state.winningCardSet.has(c), isNewStreetCard, isNewStreetCard));
    }

    // Hero Best Hand Badge
    const heroEv = evaluateBestHand(state.heroHole.concat(state.board));
    document.getElementById("heroBestHandBadge").textContent = heroEv.desc;

    // Showdown Banner
    const sdBanner = document.getElementById("showdownBanner");
    if (state.handEnded && state.winnerBannerTitle) {
      sdBanner.classList.remove("hidden");
      document.getElementById("showdownHeadline").textContent = state.winnerBannerTitle;
      document.getElementById("showdownDetail").textContent   = state.winnerBannerSub;
    } else {
      sdBanner.classList.add("hidden");
    }

    // Action Buttons & Slider
    const heroTurn = !state.handEnded && state.actor === 0;
    const bounds = computeBettingBounds(0);

    document.getElementById("nextHandRow").className = state.handEnded ? "flex items-center gap-2" : "hidden";
    document.getElementById("shortcutRow").classList.toggle("hidden", state.handEnded);
    document.getElementById("sliderRow").classList.toggle("hidden", state.handEnded);

    const btnFold = document.getElementById("btnFold");
    const btnCheckCall = document.getElementById("btnCheckCall");
    const btnBetRaise = document.getElementById("btnBetRaise");

    btnFold.disabled = !heroTurn || bounds.canCheck;
    btnCheckCall.disabled = !heroTurn;
    btnBetRaise.disabled = !heroTurn || !bounds.canRaise;

    btnCheckCall.textContent = bounds.canCheck ? "Check" : ("Call $" + bounds.toCall.toLocaleString());

    const slider = document.getElementById("raiseSlider");
    if (bounds.canRaise) {
      slider.min = bounds.minRaiseTo;
      slider.max = bounds.maxRaiseTo;
      let curVal = Number(slider.value);
      if (curVal < bounds.minRaiseTo || curVal > bounds.maxRaiseTo || animateCards) {
        curVal = bounds.minRaiseTo;
        slider.value = curVal;
      }
      slider.disabled = !heroTurn;
      document.getElementById("sliderValueLabel").textContent = "$" + curVal.toLocaleString();
      const prefix = state.cpuStreetBet === 0 ? "Bet $" : (curVal === bounds.maxRaiseTo ? "All-In $" : "Raise to $");
      btnBetRaise.textContent = prefix + curVal.toLocaleString();
    } else {
      slider.disabled = true;
      document.getElementById("sliderValueLabel").textContent = "-";
      btnBetRaise.textContent = "Raise";
    }

    // Update Developer HUD
    document.getElementById("devHudPanel").classList.toggle("hidden", !state.hudVisible);
    document.getElementById("hudStreetTag").textContent = ["PREFLOP", "FLOP", "TURN", "RIVER", "SHOWDOWN"][state.street];
    document.getElementById("hudHeroEquity").textContent = state.heroEquity.toFixed(1) + "%";
    document.getElementById("hudEquitySub").textContent = showCpu ? "vs Known AI Hole" : "vs Unseen Range";

    const potOdds = bounds.toCall > 0 ? (bounds.toCall / (state.pot + bounds.toCall)) * 100.0 : 0.0;
    document.getElementById("hudPotOdds").textContent = potOdds.toFixed(1) + "%";
    document.getElementById("hudCallCostSub").textContent = bounds.toCall > 0 ? ("To Call: $" + bounds.toCall.toLocaleString()) : "Free Check";

    const lastBb100 = state.historyBb100[state.historyBb100.length - 1];
    const bbEl = document.getElementById("hudBbPer100");
    bbEl.textContent = (lastBb100 >= 0 ? "+" : "") + lastBb100.toFixed(1);
    bbEl.className = "text-base font-extrabold mono mt-0.5 " + (lastBb100 >= 0 ? "text-emerald-400" : "text-rose-400");
    document.getElementById("hudHandsCountSub").textContent = state.handsCompleted + " hands";

    const tel = state.lastAiTelemetry;
    if (showCpu) {
      document.getElementById("hudAiCatBadge").textContent = TYPE_NAMES[tel.cat];
      const fiveStr = (tel.bestFive || []).map(cardLabel).join(" ");
      document.getElementById("hudAiBestFiveText").textContent = "[" + fiveStr + "] • " + tel.desc;
      document.getElementById("hudAiRatio").textContent = tel.aiRatio.toFixed(3);
      document.getElementById("hudAiMeanBet").textContent = "$" + tel.meanBet.toLocaleString();
      document.getElementById("hudAiRankPct").textContent = "top " + tel.rankPct.toFixed(1) + "%";
    } else {
      document.getElementById("hudAiCatBadge").textContent = "HIDDEN";
      document.getElementById("hudAiBestFiveText").textContent = "Enable [AI Cards] switch or reach Showdown";
      document.getElementById("hudAiRatio").textContent = "•••";
      document.getElementById("hudAiMeanBet").textContent = "•••";
      document.getElementById("hudAiRankPct").textContent = "•••";
    }

    document.getElementById("barProbFold").style.width  = showCpu ? (tel.pFold.toFixed(1) + "%") : "0%";
    document.getElementById("barProbCall").style.width  = showCpu ? (tel.pCall.toFixed(1) + "%") : "0%";
    document.getElementById("barProbRaise").style.width = showCpu ? (tel.pRaise.toFixed(1) + "%") : "0%";
    document.getElementById("txtProbFold").textContent  = showCpu ? (tel.pFold.toFixed(1) + "%") : "••%";
    document.getElementById("txtProbCall").textContent  = showCpu ? (tel.pCall.toFixed(1) + "%") : "••%";
    document.getElementById("txtProbRaise").textContent = showCpu ? (tel.pRaise.toFixed(1) + "%") : "••%";

    renderWeightsTable();
  }

  // ============================================================================
  // 8. High-Speed Auto Self-Play Benchmark (4-Street Hold'em AI vs Baseline AI)
  // ============================================================================
  function runAutoHoldemBenchmark(numHands) {
    if (state.isBenchmarking) return;
    state.isBenchmarking = true;
    const badge = document.getElementById("trainStatusBadge");
    badge.textContent = "Running 100 hands...";

    setTimeout(function() {
      for (let h = 0; h < numHands; h++) {
        startNewHand(true);
        let guard = 0;
        while (!state.handEnded && guard < 40) {
          guard++;
          const p = state.actor;
          const bounds = computeBettingBounds(p);
          const hole = p === 0 ? state.heroHole : state.cpuHole;
          const myBet = p === 0 ? state.heroStreetBet : state.cpuStreetBet;
          const oppBet = p === 0 ? state.cpuStreetBet : state.heroStreetBet;
          const ad = adaptHoldemHandToPokerCpp(hole, state.board);
          const effMoney = Math.min(state.heroStack + state.heroStreetBet, state.cpuStack + state.cpuStreetBet);
          const wBed = p === 0 ? sum_bet : bed;
          const wLed = p === 0 ? prev_looked : led;
          const dec = computePokerCppAiDecision(ad.cat, effMoney, myBet, oppBet, bounds.minRaiseTo, wBed, wLed);
          const target = dec.sampledBet;

          if (bounds.canCheck) {
            if (bounds.canRaise && target >= bounds.minRaiseTo) applyAction(p, "raise", target, true);
            else applyAction(p, "call", 0, true);
          } else {
            if (target < Math.min(effMoney, oppBet)) applyAction(p, "fold", 0, true);
            else if (bounds.canRaise && target >= bounds.minRaiseTo) applyAction(p, "raise", target, true);
            else applyAction(p, "call", 0, true);
          }
        }
      }
      state.isBenchmarking = false;
      badge.textContent = "Done (+100 hands)";
      logEvent("⏩ Completed 100-hand high-speed Hold'em benchmark.");
      startNewHand(false);
    }, 30);
  }

  // ============================================================================
  // 9. Wire Up All Mouse Click & Slider Listeners
  // ============================================================================
  function setPresetSize(mode) {
    if (state.handEnded || state.actor !== 0) return;
    const bounds = computeBettingBounds(0);
    if (!bounds.canRaise) return;
    const slider = document.getElementById("raiseSlider");
    let target = bounds.minRaiseTo;
    const potAfterCall = state.pot + bounds.toCall;

    if (mode === "min") {
      target = bounds.minRaiseTo;
    } else if (mode === "half") {
      target = state.cpuStreetBet + Math.round(potAfterCall * 0.5);
    } else if (mode === "pot") {
      target = state.cpuStreetBet + potAfterCall;
    } else if (mode === "allin") {
      target = bounds.maxRaiseTo;
    }
    target = Math.max(bounds.minRaiseTo, Math.min(bounds.maxRaiseTo, target));
    slider.value = target;
    document.getElementById("sliderValueLabel").textContent = "$" + target.toLocaleString();
    const prefix = state.cpuStreetBet === 0 ? "Bet $" : (target === bounds.maxRaiseTo ? "All-In $" : "Raise to $");
    document.getElementById("btnBetRaise").textContent = prefix + target.toLocaleString();
  }


  // ============================================================================
  // 10. C++17 Native Backend Bridge (Active automatically when served by poker_holdem_casino)
  // ============================================================================
  const IS_CPP_SERVER = (window.location.protocol === "http:" || window.location.protocol === "https:");
  let cppCpuPollTimer = null;

  function applyCppStateSnapshot(snap, animateCards) {
    state.handNumber = snap.handNumber;
    state.dealer = snap.dealer;
    state.street = snap.street;
    state.heroStack = snap.heroStack;
    state.cpuStack = snap.cpuStack;
    state.heroStreetBet = snap.heroStreetBet;
    state.cpuStreetBet = snap.cpuStreetBet;
    state.pot = snap.pot;
    state.lastFullRaise = snap.lastFullRaise;
    state.actor = snap.actor;
    state.handEnded = snap.handEnded;
    state.revealCpuCards = snap.revealCpuCards;
    state.openCardsDebug = snap.openCardsDebug;
    state.heroHole = snap.heroHole || [];
    state.cpuHole = snap.cpuHole || [];
    state.board = snap.board || [];
    state.winnerBannerTitle = snap.winnerBannerTitle || "";
    state.winnerBannerSub = snap.winnerBannerSub || "";
    state.winningCardSet = new Set(snap.winningCards || []);
    state.lastCpuBubble = snap.lastCpuBubble || "";
    state.heroEquity = snap.heroEquity;
    state.handsCompleted = snap.handsCompleted;
    state.cumulativeNetChips = snap.cumulativeNetChips;
    state.historyNetChips = snap.historyNetChips || [0];
    state.historyBb100 = snap.historyBb100 || [0];
    state.lastAiTelemetry = snap.aiTelemetry || state.lastAiTelemetry;

    if (snap.bed && snap.bed.length === 9) {
      for (let i = 0; i < 9; i++) bed[i] = snap.bed[i];
    }
    if (snap.led && snap.led.length === 9) {
      for (let i = 0; i < 9; i++) { led[i] = snap.led[i]; prev_looked[i] = snap.led[i]; }
    }
    if (snap.logs && Array.isArray(snap.logs)) {
      const box = document.getElementById("actionLogBox");
      box.innerHTML = "";
      snap.logs.forEach(function(line) {
        const d = document.createElement("div");
        d.textContent = line;
        box.appendChild(d);
      });
      box.scrollTop = box.scrollHeight;
    }

    const openBtn = document.getElementById("btnOpenCards");
    openBtn.textContent = state.openCardsDebug ? "👁️ AI Cards: OPEN" : "👁️ AI Cards: Hidden";
    openBtn.className = state.openCardsDebug
      ? "px-2.5 py-1 rounded-lg bg-emerald-600/30 border border-emerald-400 text-xs font-semibold text-emerald-200 transition"
      : "px-2.5 py-1 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-700 text-xs font-medium text-slate-200 transition";

    renderAll(Boolean(animateCards));
    drawPerformanceChart();

    if (cppCpuPollTimer) { clearTimeout(cppCpuPollTimer); cppCpuPollTimer = null; }
    if (!state.handEnded && state.actor === 1) {
      cppCpuPollTimer = setTimeout(function() {
        cppPost("/api/cpu_step", {}, false);
      }, 420);
    }
  }

  function cppPost(path, payload, animateCards) {
    return fetch(path, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload || {})
    })
    .then(function(r) { return r.json(); })
    .then(function(snap) {
      if (snap.sfx) playSfx(snap.sfx);
      applyCppStateSnapshot(snap, animateCards);
      return snap;
    })
    .catch(function(err) {
      console.error("C++ API error:", err);
    });
  }

  window.onload = function() {
    if (IS_CPP_SERVER) {
      const modeLbl = document.getElementById("engineModeLabel");
      if (modeLbl) modeLbl.textContent = "C++17 Native Engine Connected";
      document.getElementById("btnTrainWeights").textContent = "⚡ Train AI (5,000 C++ iter)";

      document.getElementById("btnFold").addEventListener("click", function() {
        cppPost("/api/action", { kind: "fold", amount: 0 }, false);
      });
      document.getElementById("btnCheckCall").addEventListener("click", function() {
        cppPost("/api/action", { kind: "call", amount: 0 }, false);
      });
      document.getElementById("btnBetRaise").addEventListener("click", function() {
        const target = Number(document.getElementById("raiseSlider").value);
        cppPost("/api/action", { kind: "raise", amount: target }, false);
      });
      document.getElementById("btnNextHand").addEventListener("click", function() {
        cppPost("/api/new_hand", {}, true);
      });
      document.getElementById("raiseSlider").addEventListener("input", function(e) {
        const v = Number(e.target.value);
        const bounds = computeBettingBounds(0);
        document.getElementById("sliderValueLabel").textContent = "$" + v.toLocaleString();
        const prefix = state.cpuStreetBet === 0 ? "Bet $" : (v === bounds.maxRaiseTo ? "All-In $" : "Raise to $");
        document.getElementById("btnBetRaise").textContent = prefix + v.toLocaleString();
      });
      document.getElementById("btnSizeMin").addEventListener("click", function() { setPresetSize("min"); });
      document.getElementById("btnSizeHalf").addEventListener("click", function() { setPresetSize("half"); });
      document.getElementById("btnSizePot").addEventListener("click", function() { setPresetSize("pot"); });
      document.getElementById("btnSizeAllIn").addEventListener("click", function() { setPresetSize("allin"); });
      document.getElementById("btnToggleMute").addEventListener("click", function(e) {
        soundEnabled = !soundEnabled;
        e.currentTarget.textContent = soundEnabled ? "🔊 Sound: ON" : "🔇 Sound: OFF";
      });
      document.getElementById("btnOpenCards").addEventListener("click", function() {
        cppPost("/api/toggle_open", {}, false);
      });
      document.getElementById("btnToggleHud").addEventListener("click", function(e) {
        state.hudVisible = !state.hudVisible;
        e.currentTarget.textContent = state.hudVisible ? "🧠 Dev HUD: ON" : "🧠 Dev HUD: OFF";
        renderAll(false);
        if (state.hudVisible) drawPerformanceChart();
      });
      document.getElementById("btnResetMatch").addEventListener("click", function() {
        cppPost("/api/reset", {}, true);
      });
      document.getElementById("btnTrainWeights").addEventListener("click", function() {
        const badge = document.getElementById("trainStatusBadge");
        badge.textContent = "C++ Training 5,000 iters...";
        cppPost("/api/train", { iterations: 5000 }, false).then(function(snap) {
          if (snap && snap.trainUpdates !== undefined) {
            badge.textContent = "Updated " + snap.trainUpdates + "x (C++)";
          }
        });
      });
      document.getElementById("btnAutoBench").addEventListener("click", function() {
        const badge = document.getElementById("trainStatusBadge");
        badge.textContent = "C++ 100-Hand Bench...";
        cppPost("/api/bench", { hands: 100 }, true).then(function() {
          badge.textContent = "Done (+100 C++ hands)";
        });
      });
      window.addEventListener("resize", function() {
        if (state.hudVisible) drawPerformanceChart();
      });
      fetch("/api/state").then(function(r) { return r.json(); }).then(function(snap) {
        applyCppStateSnapshot(snap, true);
      });
      return;
    }

    document.getElementById("btnFold").addEventListener("click", function() {
      applyAction(0, "fold", 0, false);
    });
    document.getElementById("btnCheckCall").addEventListener("click", function() {
      applyAction(0, "call", 0, false);
    });
    document.getElementById("btnBetRaise").addEventListener("click", function() {
      const target = Number(document.getElementById("raiseSlider").value);
      applyAction(0, "raise", target, false);
    });
    document.getElementById("btnNextHand").addEventListener("click", function() {
      startNewHand(false);
    });

    document.getElementById("raiseSlider").addEventListener("input", function(e) {
      const v = Number(e.target.value);
      const bounds = computeBettingBounds(0);
      document.getElementById("sliderValueLabel").textContent = "$" + v.toLocaleString();
      const prefix = state.cpuStreetBet === 0 ? "Bet $" : (v === bounds.maxRaiseTo ? "All-In $" : "Raise to $");
      document.getElementById("btnBetRaise").textContent = prefix + v.toLocaleString();
    });

    document.getElementById("btnSizeMin").addEventListener("click", function() { setPresetSize("min"); });
    document.getElementById("btnSizeHalf").addEventListener("click", function() { setPresetSize("half"); });
    document.getElementById("btnSizePot").addEventListener("click", function() { setPresetSize("pot"); });
    document.getElementById("btnSizeAllIn").addEventListener("click", function() { setPresetSize("allin"); });

    document.getElementById("btnToggleMute").addEventListener("click", function(e) {
      soundEnabled = !soundEnabled;
      e.currentTarget.textContent = soundEnabled ? "🔊 Sound: ON" : "🔇 Sound: OFF";
    });

    document.getElementById("btnOpenCards").addEventListener("click", function(e) {
      state.openCardsDebug = !state.openCardsDebug;
      e.currentTarget.textContent = state.openCardsDebug ? "👁️ AI Cards: OPEN" : "👁️ AI Cards: Hidden";
      e.currentTarget.className = state.openCardsDebug
        ? "px-2.5 py-1 rounded-lg bg-emerald-600/30 border border-emerald-400 text-xs font-semibold text-emerald-200 transition"
        : "px-2.5 py-1 rounded-lg bg-slate-800 hover:bg-slate-700 border border-slate-700 text-xs font-medium text-slate-200 transition";
      refreshTelemetry(false);
      renderAll(false);
    });

    document.getElementById("btnToggleHud").addEventListener("click", function(e) {
      state.hudVisible = !state.hudVisible;
      e.currentTarget.textContent = state.hudVisible ? "🧠 Dev HUD: ON" : "🧠 Dev HUD: OFF";
      renderAll(false);
      if (state.hudVisible) drawPerformanceChart();
    });

    document.getElementById("btnResetMatch").addEventListener("click", function() {
      state.heroStack = STARTING_STACK;
      state.cpuStack = STARTING_STACK;
      state.handsCompleted = 0;
      state.cumulativeNetChips = 0;
      state.historyNetChips = [0];
      state.historyBb100 = [0];
      logEvent("↺ Match & BB/100 graph reset to $20,000.");
      startNewHand(false);
      drawPerformanceChart();
    });

    document.getElementById("btnTrainWeights").addEventListener("click", function() {
      const badge = document.getElementById("trainStatusBadge");
      badge.textContent = "Training 2,000 iters...";
      setTimeout(function() {
        const updates = trainHillClimbing(2000);
        badge.textContent = "Updated " + updates + "x";
        logEvent("⚡ Hill-climbing 2,000 iters complete (" + updates + " weight improvements).");
        refreshTelemetry(false);
        renderAll(false);
      }, 20);
    });

    document.getElementById("btnAutoBench").addEventListener("click", function() {
      runAutoHoldemBenchmark(100);
    });

    window.addEventListener("resize", function() {
      if (state.hudVisible) drawPerformanceChart();
    });

    startNewHand(false);
    drawPerformanceChart();
  };
})();
</script>
</body>
</html>
)CASINO_HTML";

static string extractJsonString(const string& body, const string& key) {
    string pat = "\"" + key + "\"";
    size_t pos = body.find(pat);
    if (pos == string::npos) return "";
    size_t colon = body.find(':', pos + pat.size());
    if (colon == string::npos) return "";
    size_t q1 = body.find('"', colon + 1);
    if (q1 == string::npos) return "";
    size_t q2 = body.find('"', q1 + 1);
    if (q2 == string::npos) return "";
    return body.substr(q1 + 1, q2 - q1 - 1);
}

static int extractJsonInt(const string& body, const string& key, int fallback) {
    string pat = "\"" + key + "\"";
    size_t pos = body.find(pat);
    if (pos == string::npos) return fallback;
    size_t colon = body.find(':', pos + pat.size());
    if (colon == string::npos) return fallback;
    size_t p = colon + 1;
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t')) p++;
    if (p >= body.size()) return fallback;
    return atoi(body.c_str() + p);
}

string handleApiRequest(HoldemEngine& engine, const string& method, const string& path, const string& body) {
    if (method == "GET" && path == "/api/state") {
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/new_hand") {
        engine.startNewHand(false);
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/action") {
        string kind = extractJsonString(body, "kind");
        int amount  = extractJsonInt(body, "amount", 0);
        engine.applyAction(0, kind, amount, false);
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/cpu_step") {
        engine.stepCpu(false);
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/toggle_open") {
        engine.openCardsDebug = !engine.openCardsDebug;
        engine.refreshTelemetry(false);
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/reset") {
        engine.resetAll();
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/train") {
        int iters = extractJsonInt(body, "iterations", 5000);
        iters = max(100, min(100000, iters));
        int upd = engine.trainer.runHillClimbing(iters);
        engine.lastTrainUpdates = upd;
        engine.pushLog("⚡ C++ Hill-Climbing " + to_string(iters) + " iters complete (" + to_string(upd) + " updates).");
        engine.refreshTelemetry(false);
        return engine.toJson();
    }
    if (method == "POST" && path == "/api/bench") {
        int hands = extractJsonInt(body, "hands", 100);
        hands = max(1, min(2000, hands));
        engine.runBenchmarkHands(hands);
        return engine.toJson();
    }
    return "{\"error\":\"not_found\"}";
}

// =====================================================================================
// 7. Comprehensive Automated Self-Test Suite (--selftest)
// =====================================================================================
int runSelfTests() {
    cout << "[SelfTest 1/5] Verifying 7-Card Evaluator (21=7C5 Combinations & Kickers)..." << endl;
    auto mk = [](int rank2toA, int suit0to3) { return (rank2toA << 2) | suit0to3; };

    // Royal Flush: A♠ K♠ Q♠ J♠ 10♠ + 2♥ 7♦
    BestHandEval rf = evaluateBestHand({mk(12,0), mk(11,0), mk(10,0), mk(9,0), mk(8,0), mk(0,1), mk(5,2)});
    assert(rf.cat == 8 && rf.desc == "Royal Flush");

    // Wheel Straight A-2-3-4-5 vs 6-high Straight
    BestHandEval wheel = evaluateBestHand({mk(12,0), mk(0,1), mk(1,2), mk(2,3), mk(3,0), mk(9,1), mk(11,2)});
    BestHandEval sixHi = evaluateBestHand({mk(4,0), mk(0,1), mk(1,2), mk(2,3), mk(3,0), mk(9,1), mk(11,2)});
    assert(wheel.cat == 4 && wheel.desc == "Straight, Five High");
    assert(sixHi.cat == 4 && sixHi.score > wheel.score);

    // Two Pair, Aces and Kings with Queen kicker vs Jack kicker
    BestHandEval tpQ = evaluateBestHand({mk(12,0), mk(12,1), mk(11,2), mk(11,3), mk(10,0), mk(2,1), mk(4,2)});
    BestHandEval tpJ = evaluateBestHand({mk(12,2), mk(12,3), mk(11,0), mk(11,1), mk(9,0),  mk(2,3), mk(4,1)});
    assert(tpQ.cat == 2 && tpQ.desc == "Two Pair, Aces and Kings");
    assert(tpQ.score > tpJ.score);

    cout << "[SelfTest 2/5] Verifying Hold'em Blinds, Min-Raise & All-In Excess Return..." << endl;
    HoldemEngine eng;
    eng.heroStack = 25000;
    eng.cpuStack  = 15000;
    eng.dealer    = 1; // Next hand dealer becomes 0 (Hero = SB $100, CPU = BB $200)
    eng.startNewHand(true);
    assert(eng.dealer == 0 && eng.actor == 0);
    assert(eng.heroStreetBet == 100 && eng.cpuStreetBet == 200 && eng.pot == 300);
    BettingBounds b0 = eng.getBounds(0);
    assert(b0.minRaiseTo == 400 && b0.maxRaiseTo == 25000);

    // Hero shoves $25,000 All-In; CPU calls All-In with $15,000 -> $10,000 uncalled excess MUST return to Hero!
    eng.applyAction(0, "raise", 25000, true);
    assert(eng.heroStack == 0 && eng.heroStreetBet == 25000 && eng.actor == 1);
    eng.applyAction(1, "call", 0, true);
    assert(eng.handEnded && eng.board.size() == 5);
    assert(eng.heroStack + eng.cpuStack == 40000);
    assert(eng.heroStack == 10000 || eng.heroStack == 40000 || eng.heroStack == 25000);

    cout << "[SelfTest 3/5] Verifying Preserved poker.cpp AI Decision & Probabilities..." << endl;
    AiDecisionOutput dHigh = computePokerCppDecision(0, 20000, 100, 200, 400, bed, led);
    AiDecisionOutput dQuad = computePokerCppDecision(7, 20000, 100, 200, 400, bed, led);
    assert(fabs((dHigh.pFold + dHigh.pCall + dHigh.pRaise) - 100.0) < 1e-6);
    assert(fabs(dQuad.pRaise - 100.0) < 1e-6 && dQuad.sampledBet == 20000);

    cout << "[SelfTest 4/5] Verifying Native C++ Hill-Climbing Weight Learning (1,000 iters)..." << endl;
    int upd = eng.trainer.runHillClimbing(1000);
    cout << "  -> Completed 1,000 x 100 self_battle games; weight updates accepted: " << upd << endl;

    cout << "[SelfTest 5/5] Verifying HTTP JSON API Endpoints & 100-Hand Hold'em Benchmark..." << endl;
    eng.resetAll();
    string json1 = handleApiRequest(eng, "POST", "/api/bench", "{\"hands\":100}");
    assert(json1.find("\"handsCompleted\":100") != string::npos);
    assert(eng.heroStack + eng.cpuStack + eng.pot == 40000);

    cout << "ALL C++17 HOLD'EM & POKER.CPP AI SELF-TESTS PASSED!" << endl;
    return 0;
}

static void closeSock(SOCKET s) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

static void openBrowserUrl(const string& url) {
#ifdef _WIN32
    string cmd = "start \"\" \"" + url + "\"";
    int rc = system(cmd.c_str());
    (void)rc;
#elif __APPLE__
    string cmd = "open \"" + url + "\" >/dev/null 2>&1 &";
    int rc = system(cmd.c_str());
    (void)rc;
#else
    string cmd = "xdg-open \"" + url + "\" >/dev/null 2>&1 &";
    int rc = system(cmd.c_str());
    (void)rc;
#endif
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (string(argv[i]) == "--selftest") {
            return runSelfTests();
        }
    }

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        cerr << "WSAStartup failed." << endl;
        return 1;
    }
#endif

    HoldemEngine engine;
    engine.startNewHand(false);

    SOCKET serverSock = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSock == INVALID_SOCKET) {
        cerr << "Failed to create socket." << endl;
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));
#else
    setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    int port = 18080;
    bool bound = false;
    for (int p = 18080; p <= 18099; p++) {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons((uint16_t)p);
        if (::bind(serverSock, (sockaddr*)&addr, sizeof(addr)) == 0) {
            port = p;
            bound = true;
            break;
        }
    }
    if (!bound || listen(serverSock, 16) != 0) {
        cerr << "Failed to bind local port 18080..18099." << endl;
        closeSock(serverSock);
        return 1;
    }

    string url = "http://127.0.0.1:" + to_string(port) + "/";
    cout << "====================================================================\n"
         << " ROYAL EMERALD — No-Limit Texas Hold'em Casino GUI (C++17 Backend)\n"
         << " Server running at: " << url << "\n"
         << " (Close this window at any time to exit — 100% Mouse GUI Operation)\n"
         << "====================================================================" << endl;

    openBrowserUrl(url);

    while (true) {
        sockaddr_in clientAddr{};
        socket_len_t clientLen = sizeof(clientAddr);
        SOCKET clientSock = accept(serverSock, (sockaddr*)&clientAddr, &clientLen);
        if (clientSock == INVALID_SOCKET) continue;

        string req;
        char buf[4096];
        int n = recv(clientSock, buf, sizeof(buf), 0);
        if (n > 0) {
            req.append(buf, n);
            size_t hdrEnd = req.find("\r\n\r\n");
            if (hdrEnd != string::npos) {
                size_t clPos = req.find("Content-Length:");
                if (clPos == string::npos) clPos = req.find("content-length:");
                if (clPos != string::npos && clPos < hdrEnd) {
                    int contentLen = atoi(req.c_str() + clPos + 15);
                    while ((int)(req.size() - (hdrEnd + 4)) < contentLen) {
                        int m = recv(clientSock, buf, sizeof(buf), 0);
                        if (m <= 0) break;
                        req.append(buf, m);
                    }
                }
            }
        }

        if (!req.empty()) {
            istringstream iss(req);
            string method, path;
            iss >> method >> path;
            size_t qPos = path.find('?');
            if (qPos != string::npos) path = path.substr(0, qPos);

            size_t hdrEnd = req.find("\r\n\r\n");
            string body = (hdrEnd != string::npos) ? req.substr(hdrEnd + 4) : "";

            string respBody;
            string contentType = "application/json; charset=utf-8";

            if (method == "GET" && (path == "/" || path == "/index.html")) {
                contentType = "text/html; charset=utf-8";
                ifstream extHtml("casino_frontend.html", ios::binary);
                if (extHtml.good()) {
                    ostringstream hss;
                    hss << extHtml.rdbuf();
                    respBody = hss.str();
                } else {
                    respBody = EMBEDDED_CASINO_HTML;
                }
            } else if (path.rfind("/api/", 0) == 0) {
                respBody = handleApiRequest(engine, method, path, body);
            } else {
                respBody = "{}";
            }

            ostringstream resp;
            resp << "HTTP/1.1 200 OK\r\n"
                 << "Content-Type: " << contentType << "\r\n"
                 << "Content-Length: " << respBody.size() << "\r\n"
                 << "Cache-Control: no-store\r\n"
                 << "Connection: close\r\n\r\n"
                 << respBody;
            string wire = resp.str();
            size_t sent = 0;
            while (sent < wire.size()) {
                int w = send(clientSock, wire.data() + sent, (int)(wire.size() - sent), 0);
                if (w <= 0) break;
                sent += (size_t)w;
            }
        }
        closeSock(clientSock);
    }

    closeSock(serverSock);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
