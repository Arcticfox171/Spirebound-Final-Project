#pragma once

#include "battle/BattleConfig.h"
#include "battle/BattleEngine.h"
#include "content/GameplayData.h"
#include "ui/battle/IBattleSession.h"

#include <memory>

namespace ui {

// Local battle session backed directly by Member A's battle::BattleEngine
// and Member B's content::makeContentRegistry.
class LocalBattleSession final : public IBattleSession {
public:
    LocalBattleSession(std::shared_ptr<const content::GameplayData> data,
                       const battle::BattleConfig& config,
                       battle::EntityId local_player_id = 1,
                       bool multiplayer = false);

    [[nodiscard]] const battle::BattleState& getState() const override {
        return engine_.getState();
    }
    [[nodiscard]] const std::vector<battle::BattleEvent>& getLog() const override {
        return engine_.getLog();
    }
    [[nodiscard]] battle::EntityId getLocalPlayerId() const override { return local_player_id_; }
    [[nodiscard]] bool isMultiplayer() const override { return multiplayer_; }
    [[nodiscard]] bool isFinished() const override { return engine_.isFinished(); }

    [[nodiscard]] const battle::ValidationResult& startupStatus() const noexcept {
        return startup_status_;
    }

    [[nodiscard]] std::optional<CardViewInfo> findCardInfo(
        const battle::CardId& id) const override;
    [[nodiscard]] std::optional<CharacterViewInfo> findCharacterInfo(
        const battle::CharacterId& id) const override;
    [[nodiscard]] std::optional<EnemyViewInfo> findEnemyInfo(
        const battle::EnemyId& id) const override;
    [[nodiscard]] std::optional<RelicViewInfo> findRelicInfo(
        const battle::RelicId& id) const override;

    battle::ValidationResult submitCommand(const battle::BattleCommand& command) override;

    void setUpdateListener(UpdateCallback callback) override;
    void setFeedbackListener(FeedbackCallback callback) override;

private:
    std::shared_ptr<const content::GameplayData> data_;
    battle::BattleEngine engine_;
    battle::EntityId local_player_id_ = 1;
    bool multiplayer_ = false;
    battle::ValidationResult startup_status_;
    UpdateCallback update_listener_;
    FeedbackCallback feedback_listener_;
};

}  // namespace ui
