#include "PracticeBattle.h"

#include <algorithm>
#include <sstream>

namespace demo {
namespace {
std::string cardId(int player, int slot) {
    return std::to_string((player + 1) * 100 + slot + 1);
}
}  // namespace

std::string PracticeBattle::start(const std::array<lan::Player, 2>&) {
    *this = PracticeBattle{};
    return {};
}

bool PracticeBattle::finished() const {
    return enemyHp_ == 0 || fighters_[0].hp == 0 || fighters_[1].hp == 0;
}

std::string PracticeBattle::act(lan::Seat actor, const std::string& command) {
    if (finished()) return "already_finished";
    const int player = actor == lan::Seat::Host ? 0 : 1;
    if (player != active_) return "not_your_turn";
    if (command == "end") {
        active_ = 1 - active_;
        if (active_ == 0) {
            for (auto& fighter : fighters_) {
                fighter.hp = std::max(0, fighter.hp - 2);
                fighter.energy = 2;
                fighter.used[0] = fighter.used[1] = false;
            }
        }
        return {};
    }
    std::istringstream input(command);
    std::string verb, id, target, extra;
    if (!(input >> verb >> id >> target) || verb != "play" || (input >> extra))
        return "bad_action";
    if (target != "enemy") return "bad_target";
    auto& fighter = fighters_[player];
    int slot = 0;
    if (id == cardId(player, 1)) slot = 1;
    else if (id != cardId(player, 0)) return "not_your_card";
    if (fighter.used[slot]) return "card_used";
    const int cost = slot + 1;
    if (fighter.energy < cost) return "low_energy";
    fighter.used[slot] = true;
    fighter.energy -= cost;
    enemyHp_ = std::max(0, enemyHp_ - (slot == 0 ? 2 : 6));
    return {};
}

std::string PracticeBattle::viewFor(lan::Seat viewer) const {
    const int me = viewer == lan::Seat::Host ? 0 : 1;
    std::ostringstream out;
    out << "enemy=" << enemyHp_ << " hp=" << fighters_[0].hp << "," << fighters_[1].hp
        << " energy=" << fighters_[0].energy << "," << fighters_[1].energy;
    if (finished()) {
        out << " result=" << (enemyHp_ == 0 ? "WIN" : "LOSE");
    } else {
        out << " turn=P" << (active_ + 1) << " intent=hit_both_2 hand=";
        for (int slot = 0; slot < 2; ++slot) {
            if (!fighters_[me].used[slot])
                out << "[" << cardId(me, slot) << " cost=" << slot + 1
                    << " damage=" << (slot == 0 ? 2 : 6) << "]";
        }
    }
    return out.str();
}
}  // namespace demo
