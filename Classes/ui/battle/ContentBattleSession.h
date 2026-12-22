#pragma once

#include "content/GameplayData.h"
#include "ui/battle/IBattleSession.h"

#include <memory>

namespace ui {

// Both modes display the same registered cards, characters, enemies and relics.
class ContentBattleSession : public IBattleSession {
public:
    [[nodiscard]] std::optional<CardViewInfo> findCardInfo(
        const battle::CardId& id) const override;
    [[nodiscard]] std::optional<CharacterViewInfo> findCharacterInfo(
        const battle::CharacterId& id) const override;
    [[nodiscard]] std::optional<EnemyViewInfo> findEnemyInfo(
        const battle::EnemyId& id) const override;
    [[nodiscard]] std::optional<RelicViewInfo> findRelicInfo(
        const battle::RelicId& id) const override;
    [[nodiscard]] std::optional<CardPreview> previewCard(
        const battle::CardId& id,
        const battle::BattleState& state,
        std::optional<battle::EntityId> target_enemy_id) const override;

    void setUpdateListener(UpdateCallback callback) override;
    void setFeedbackListener(FeedbackCallback callback) override;

protected:
    explicit ContentBattleSession(std::shared_ptr<const content::GameplayData> data);

    std::shared_ptr<const content::GameplayData> data_;
    UpdateCallback update_listener_;
    FeedbackCallback feedback_listener_;
};

}  // namespace ui
