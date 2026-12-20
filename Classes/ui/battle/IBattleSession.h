#pragma once

#include "battle/BattleCommand.h"
#include "battle/BattleEvent.h"
#include "battle/BattleResult.h"
#include "battle/BattleState.h"
#include "battle/BattleTypes.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ui {

struct CardViewInfo {
    battle::CardId id;
    std::string name;
    std::string description;
    std::string ownerCharacterId;
    int cost = 0;
    battle::CardType type = battle::CardType::Skill;
    battle::TargetType targetType = battle::TargetType::None;
    bool isRare = false;
    bool exhaust = false;
    bool targetsAllEnemies = false;
};

struct CharacterViewInfo {
    battle::CharacterId id;
    std::string name;
    std::string description;
};

struct EnemyViewInfo {
    battle::EnemyId id;
    std::string name;
};

struct RelicViewInfo {
    battle::RelicId id;
    std::string name;
    std::string description;
};

// Shared battle session interface consumed by BattleScene.
// Single-player runs use LocalBattleSession (later backed by Member A's BattleEngine).
// LAN co-op mode (Member D) implements this interface to forward commands to the host
// and push synchronized BattleState snapshots + incremental BattleEvents to BattleScene.
class IBattleSession {
public:
    using UpdateCallback =
        std::function<void(const battle::BattleState&, const std::vector<battle::BattleEvent>&)>;
    using FeedbackCallback = std::function<void(const battle::ValidationResult&)>;

    virtual ~IBattleSession() = default;

    [[nodiscard]] virtual const battle::BattleState& getState() const = 0;
    [[nodiscard]] virtual const std::vector<battle::BattleEvent>& getLog() const = 0;
    [[nodiscard]] virtual battle::EntityId getLocalPlayerId() const = 0;
    [[nodiscard]] virtual bool isMultiplayer() const = 0;
    [[nodiscard]] virtual bool isFinished() const = 0;

    [[nodiscard]] virtual std::optional<CardViewInfo> findCardInfo(
        const battle::CardId& id) const = 0;
    [[nodiscard]] virtual std::optional<CharacterViewInfo> findCharacterInfo(
        const battle::CharacterId& id) const = 0;
    [[nodiscard]] virtual std::optional<EnemyViewInfo> findEnemyInfo(
        const battle::EnemyId& id) const = 0;
    [[nodiscard]] virtual std::optional<RelicViewInfo> findRelicInfo(
        const battle::RelicId& id) const = 0;

    // Submits a player operation (PlayCard or EndTurn).
    // On invalid operations, returns a failed ValidationResult without mutating state.
    virtual battle::ValidationResult submitCommand(const battle::BattleCommand& command) = 0;

    // Optional hooks for asynchronous / network-driven updates (Member D).
    virtual void setUpdateListener(UpdateCallback callback) = 0;
    virtual void setFeedbackListener(FeedbackCallback callback) = 0;
    virtual void poll(float dt) { (void)dt; }
};

}  // namespace ui
