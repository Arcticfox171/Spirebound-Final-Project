#pragma once

#include "lan/Session.h"
#include "ui/battle/ContentBattleSession.h"

namespace ui {

// Owned across scene changes. Only the host creates a battle engine.
class CoopRoom {
    // Session holds a non-owning Battle pointer. Destroy the session first.
    std::unique_ptr<lan::Battle> engine_;

public:
    static constexpr std::uint16_t port = 39527;
    CoopRoom();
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

private:
    bool refresh();
    battle::ValidationResult reject(const std::string& code);

    std::shared_ptr<CoopRoom> room_;
    std::function<void(std::string)> on_interrupted_;
    battle::EntityId player_id_;
    std::uint64_t room_revision_ = 0;
    battle::BattleState state_;
    std::vector<battle::BattleEvent> log_;
};

}  // namespace ui
