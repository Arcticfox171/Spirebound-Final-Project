#pragma once

#include "battle/BattleConfig.h"
#include "content/GameplayData.h"
#include "ui/battle/IBattleSession.h"

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace ui {

// Local playable battle session adhering to Classes/battle/*.h contracts and
// Classes/content/GameplayData rules. Once Member A's BattleEngine.cpp and
// Member B's ContentRegistry adapter land on main, this class can swap its
// internals to delegate directly to battle::BattleEngine with zero UI changes.
class LocalBattleSession final : public IBattleSession {
public:
    LocalBattleSession(std::shared_ptr<const content::GameplayData> data,
                       const battle::BattleConfig& config,
                       battle::EntityId local_player_id = 1,
                       bool multiplayer = false);

    [[nodiscard]] const battle::BattleState& getState() const override { return state_; }
    [[nodiscard]] const std::vector<battle::BattleEvent>& getLog() const override {
        return log_;
    }
    [[nodiscard]] battle::EntityId getLocalPlayerId() const override { return local_player_id_; }
    [[nodiscard]] bool isMultiplayer() const override { return multiplayer_; }
    [[nodiscard]] bool isFinished() const override {
        return state_.phase == battle::BattlePhase::Finished;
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
    void startBattle(const battle::BattleConfig& config);
    battle::ValidationResult validateCommand(const battle::BattleCommand& command) const;

    battle::PlayerState* findPlayer(battle::EntityId id);
    const battle::PlayerState* findPlayer(battle::EntityId id) const;
    battle::EnemyState* findEnemy(battle::EntityId id);
    const battle::EnemyState* findEnemy(battle::EntityId id) const;
    battle::UnitState* findUnit(battle::EntityId id);
    const battle::UnitState* findUnit(battle::EntityId id) const;

    std::uint64_t appendEvent(battle::BattleEventData data,
                              std::optional<battle::EntityId> source_id = std::nullopt,
                              std::optional<battle::CardInstanceId> source_card = std::nullopt,
                              std::optional<battle::RelicId> source_relic = std::nullopt);

    void shuffleDrawPile(battle::PlayerState& player);
    void drawCards(battle::PlayerState& player, int count,
                   std::optional<battle::EntityId> source_id,
                   std::optional<battle::CardInstanceId> source_card,
                   std::optional<battle::RelicId> source_relic);

    void applyDamage(battle::UnitState& target, int amount,
                     std::optional<battle::EntityId> source_id,
                     std::optional<battle::CardInstanceId> source_card,
                     std::optional<battle::RelicId> source_relic);
    void applyBlock(battle::UnitState& target, int amount,
                    std::optional<battle::EntityId> source_id,
                    std::optional<battle::CardInstanceId> source_card,
                    std::optional<battle::RelicId> source_relic);
    void applyPoison(battle::UnitState& target, int stacks,
                     std::optional<battle::EntityId> source_id,
                     std::optional<battle::CardInstanceId> source_card,
                     std::optional<battle::RelicId> source_relic);
    void removePoison(battle::UnitState& target, int stacks,
                      std::optional<battle::EntityId> source_id,
                      std::optional<battle::CardInstanceId> source_card,
                      std::optional<battle::RelicId> source_relic);
    void applyHeal(battle::UnitState& target, int amount,
                   std::optional<battle::EntityId> source_id,
                   std::optional<battle::CardInstanceId> source_card,
                   std::optional<battle::RelicId> source_relic);

    void applyTurnStartStatus(battle::UnitState& unit);
    void runPlayerTurnStart(battle::PlayerState& player);
    void triggerRelicsForEvent(battle::EntityId owner_id, content::Relic::Trigger trigger,
                               std::uint64_t trigger_sequence, const std::string& card_id = {});
    void refreshEnemyIntents();
    std::optional<battle::EnemyIntent> computeEnemyIntent(const battle::EnemyState& enemy) const;
    void resolveEnemyTurn();
    bool checkBattleEnd();

    std::shared_ptr<const content::GameplayData> data_;
    battle::BattleState state_;
    std::vector<battle::BattleEvent> log_;
    std::vector<battle::BattleEvent> pending_batch_;
    std::mt19937 rng_;
    std::uint64_t next_sequence_ = 1;
    battle::CardInstanceId next_card_instance_id_ = 1;
    battle::EntityId local_player_id_ = 1;
    bool multiplayer_ = false;
    UpdateCallback update_listener_;
    FeedbackCallback feedback_listener_;
};

}  // namespace ui
