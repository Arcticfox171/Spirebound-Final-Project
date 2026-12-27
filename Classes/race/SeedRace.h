#pragma once

#include "adventure/AdventureRun.h"
#include "battle/BattleEvent.h"
#include "lan/Session.h"

#include <array>
#include <memory>
#include <string>

namespace race {

// Each player's route is independent. Only the host applies scoring rules.
struct Progress {
    int node = -1;
    int floor = 1;
    int hp = 0;
    int maxHp = 0;
    int normal = 0;
    int elite = 0;
    int stops = 0;
    int flawless = 0;
    int quick = 0;
    bool shortcut = false;
    bool victory = false;
    bool done = false;

    int routePoints() const;
    int skillPoints() const;
    int healthPoints() const;
    int total() const;
};

struct Board {
    std::uint32_t seed = 0;
    std::array<Progress, 2> players{};
    bool finished() const { return players[0].done && players[1].done; }
};

bool tookDamage(const std::vector<battle::BattleEvent>& log, battle::EntityId player);

// The existing LAN transport assigns seats and orders updates. One epoch
// spans the race so simultaneous progress reports don't invalidate each other.
class Referee final : public lan::Battle {
public:
    explicit Referee(std::shared_ptr<const content::GameplayData> data);
    std::string start(const std::array<lan::Player, 2>& players) override;
    std::string startWithSeed(const std::array<lan::Player, 2>& players, std::uint32_t seed);
    std::string act(lan::Seat seat, const std::string& command) override;
    bool finished() const override { return board_.finished(); }
    const Board& board() const { return board_; }
    std::string viewFor(lan::Seat) const override;
    std::uint64_t actionEpoch() const override { return 1; }

private:
    adventure::AdventureRun map_;
    Board board_;
    std::array<int, 2> fighting_{{-1, -1}};
};

class Room {
public:
    static constexpr std::uint16_t port = 39527;
    static constexpr std::uint16_t alternatePort = 39528;
    const std::shared_ptr<const content::GameplayData> data;
private:
    Referee referee_;
public:
    Room();
    lan::Session network;
    bool host(std::uint16_t listenPort = port);
    std::shared_ptr<adventure::AdventureRun> begin();
    void poll();
    void leave();
    void enterFight(int node, int hp);
    void updateHp(int hp);
    void finishFight(const battle::BattleState& state, const std::vector<battle::BattleEvent>& log);
    void visit(int node, int hp);
    bool solo() const { return solo_; }
    const Board& board() const { return board_; }
    const Progress& me() const { return board_.players[seat_]; }
    const Progress& peer() const { return board_.players[1 - seat_]; }

private:
    bool refresh();
    void send(const std::string& message);
    Board board_;
    int seat_ = 0;
    int fighting_ = -1;
    int lastHp_ = 0;
    std::uint64_t revision_ = 0;
    bool solo_ = false;
};

}  // namespace race
