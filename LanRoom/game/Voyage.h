#pragma once
#include "lan/Session.h"
#include <random>
#include <vector>

namespace fog {
using std::string;
using std::vector;
using std::to_string;

enum Kind { Hook, Brace, Ink, Spear, Veil, Flare, Bloom, Reef, Storm, Count };
struct Card {
    const char* name;
    const char* effect;
    int cost, damage, guard, poison;
};
extern const Card cards[Count];
extern const char* const enemies[3];
struct Copy { int id, kind; };

struct Stats {
    int hp = 42, shield = 0, energy = 3, draw = 0, discard = 0;
};

struct View {
    int count = 1, active = 0, round = 1, enemy = 0;
    int hp = 0, maximum = 0, shield = 0, poison = 0;
    int attack = 0, defend = 0;
    Stats party[2];
    vector<Copy> hand;
    vector<string> log;
    bool won() const { return hp == 0; }
    bool over() const;
    string encode() const;
    static bool decode(const string& data, View& result);
};

class Voyage final : public lan::Battle {
public:
    explicit Voyage(unsigned seed = std::random_device{}()) : random_(seed) {}
    string start(const std::array<lan::Player, 2>& players) override;
    string act(lan::Seat actor, const string& command) override;
    bool finished() const override { return state_.over(); }
    string viewFor(lan::Seat seat) const override;
    void solo(int enemy);
    bool reward(int kind);
    View view(int viewer) const;
private:
    struct Piles { vector<Copy> hand, draw, discard; };
    std::mt19937 random_;
    View state_;
    Piles piles_[2];
    void setup(int count, int enemy, int hp, int reward);
    void intent();
    void draw(int seat);
    void end();
    void log(const string& line);
    void play(int seat, const Card& card);
};

inline lan::Config settings() { return {"fog-1", {"keeper"}}; }
} // namespace fog
