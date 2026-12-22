#pragma once

#include "battle/BattleEvent.h"
#include "content/Card.h"

#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace ui {

// The icon, action announcement and log must refer to the same target and value.
struct IntentText {
    std::string value;
    std::string caption;
    std::string description;
};

[[nodiscard]] IntentText describeIntent(const battle::EnemyIntent& intent,
                                        battle::EntityId local_player_id,
                                        bool cooperative);
[[nodiscard]] std::string phaseName(int phase_index);

enum class CardValueTrend { Normal, Buffed, Debuffed, Mixed };

struct CardPreview {
    std::string description;
    std::string tooltip;
    std::string targetSummary;
    CardValueTrend trend = CardValueTrend::Normal;
};

[[nodiscard]] int previewAttackDamage(int base_damage, const battle::UnitState& source,
                                      const battle::UnitState& target);
[[nodiscard]] int previewCardBlock(int base_block, const battle::UnitState& player,
                                   bool apply_dexterity);
[[nodiscard]] CardPreview previewCard(const content::CardSpec& card,
                                      const battle::BattleState& state,
                                      battle::EntityId player_id,
                                      std::optional<battle::EntityId> target_enemy_id);

struct EffectHelp {
    std::string name;
    std::string detail;
};

[[nodiscard]] const std::vector<EffectHelp>& effectGlossary();
[[nodiscard]] std::string explainCardEffects(const std::string& description);

// EndTurn may contain several enemy actions and the next player turn. Only
// present the final snapshot once all intermediate steps have been shown.
struct BattleStep {
    std::vector<battle::BattleEvent> events;
    std::optional<battle::EnemyAction> preview;
};

void enqueueBattleEvents(std::deque<BattleStep>& steps,
                         const std::vector<battle::BattleEvent>& events);
void applyCombatDisplay(battle::BattleState& display, const BattleStep& step);

}  // namespace ui
