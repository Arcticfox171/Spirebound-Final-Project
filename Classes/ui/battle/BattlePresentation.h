#pragma once

#include "battle/BattleEvent.h"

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
