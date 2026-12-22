#pragma once

#include "lan/Session.h"
#include "ui/battle/ContentBattleSession.h"

namespace ui {

class CoopMatch;
enum class CoopPrompt { None, Idle, Disconnected, Rejoin };
enum class CoopChoice { Wait, Withdraw, TakeOver, Leave, Accept, Decline };

struct CoopStats {
    struct Role {
        std::uint64_t damage = 0, block = 0, lost = 0, healed = 0, cards = 0;
    };
    std::array<Role, 2> roles{};
    std::uint64_t poison = 0;
};

CoopStats summarizeCoop(const std::vector<battle::BattleEvent>& events);

// Owned across scene changes. Only the host creates a battle engine.
class CoopRoom {
    // Session holds a non-owning Battle pointer. Destroy the session first.
    friend class LanBattleSession;
    std::unique_ptr<CoopMatch> engine_;

public:
    static constexpr std::uint16_t port = 39527;
    static std::string newKey();
    explicit CoopRoom(std::string key = newKey());
    std::string lastHost;
    ~CoopRoom();
    bool host(std::uint16_t listen_port = port);

    const std::shared_ptr<const content::GameplayData> data;
    lan::Session network;
};

std::string roomMessage(const std::string& code);

// One instance per match. Keep the final snapshot while the other player
// dismisses the result or leaves the room.
class LanBattleSession final : public ContentBattleSession {
public:
    explicit LanBattleSession(std::shared_ptr<CoopRoom> room,
                              std::function<void(std::string)> on_interrupted = {});

    const battle::BattleState& getState() const override { return state_; }
    const std::vector<battle::BattleEvent>& getLog() const override { return log_; }
    battle::EntityId getLocalPlayerId() const override { return player_id_; }
    bool isMultiplayer() const override { return true; }
    bool isFinished() const override { return state_.phase == battle::BattlePhase::Finished; }
    battle::ValidationResult submitCommand(const battle::BattleCommand& command) override;
    void poll(float dt) override;

    CoopPrompt prompt() const;
    int countdown() const;
    bool waitingForPeer() const;
    bool canWithdraw() const;
    bool observing() const { return controller_ && controller_ != seat_; }
    bool takingOver() const { return controller_ == seat_ && !withdrawn_; }
    CoopStats report() const;
    bool rejoined() const { return rejoined_; }
    bool detached() const { return offline_; }
    battle::EntityId seat() const { return seat_; }
    battle::EntityId controller() const { return controller_; }
    battle::EntityId withdrawn() const { return withdrawn_; }
    bool canSwitch() const;
    void choose(CoopChoice choice);
    void switchCharacter();

private:
    bool refresh();
    bool applyView(const std::string& payload);
    battle::ValidationResult send(const std::string& command);
    void interrupt(std::string message);
    battle::ValidationResult reject(const std::string& code);

    std::shared_ptr<CoopRoom> room_;
    std::function<void(std::string)> on_interrupted_;
    const battle::EntityId seat_;
    battle::EntityId player_id_;
    battle::EntityId controller_ = 0;
    battle::EntityId withdrawn_ = 0;
    CoopStats earlier_;
    bool rejoined_ = false;
    bool offline_ = false;
    bool deciding_ = false;
    bool closed_ = false;
    std::uint64_t room_revision_ = 0;
    battle::BattleState state_;
    std::vector<battle::BattleEvent> log_;
};

}  // namespace ui
