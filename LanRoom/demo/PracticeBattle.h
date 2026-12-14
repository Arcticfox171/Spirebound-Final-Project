#pragma once

#include "lan/Session.h"

namespace demo {
inline lan::Config settings() {
    return {"practice-1", {"A", "B"}};
}

// Deliberately small test fixture. No production game rules live in lan_room.
class PracticeBattle final : public lan::Battle {
public:
    std::string start(const std::array<lan::Player, 2>& players) override;
    std::string act(lan::Seat actor, const std::string& command) override;
    bool finished() const override;
    std::string viewFor(lan::Seat viewer) const override;

private:
    struct Fighter {
        int hp = 6;
        int energy = 2;
        bool used[2] = {};
    };
    Fighter fighters_[2];
    int enemyHp_ = 12;
    int active_ = 0;
};
}  // namespace demo
