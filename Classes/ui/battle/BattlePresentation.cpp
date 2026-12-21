#include "ui/battle/BattlePresentation.h"

#include <cstdint>
#include <variant>

namespace ui {
namespace {

std::string friendlyActionName(const std::string& action_id) {
    if (action_id == "bite") return "撕咬";
    if (action_id == "brace") return "架盾";
    if (action_id == "smash") return "重击";
    if (action_id == "strike") return "猛击";
    if (action_id == "slash") return "斩击";
    if (action_id == "guard") return "坚守";
    if (action_id == "enraged") return "狂暴重击";
    if (action_id == "toxic_mist") return "毒雾";
    if (action_id == "prepare") return "蓄力";
    if (action_id == "idle") return "待机";
    if (action_id == "poison_lethal") return "中毒致死，无行动";
    return action_id;
}

template <typename Event>
const Event* effectOn(const battle::BattleEvent& event, battle::EntityId id) {
    const auto* effect = std::get_if<Event>(&event.data);
    return effect && effect->targetId == id ? effect : nullptr;
}

void updateUnitDisplay(battle::UnitState& unit, const battle::BattleEvent& event) {
    if (const auto* hit = effectOn<battle::DamageDealt>(event, unit.id)) {
        unit.hp -= hit->hpLost;
        unit.block -= hit->blockAbsorbed;
    } else if (const auto* loss = effectOn<battle::HpLost>(event, unit.id)) {
        unit.hp -= loss->amount;
    } else if (const auto* heal = effectOn<battle::HpHealed>(event, unit.id)) {
        unit.hp += heal->amount;
    } else if (const auto* gained = effectOn<battle::BlockGained>(event, unit.id)) {
        unit.block += gained->amount;
    } else if (const auto* lost = effectOn<battle::BlockLost>(event, unit.id)) {
        unit.block -= lost->amount;
    } else if (const auto* poison = effectOn<battle::PoisonChanged>(event, unit.id)) {
        unit.poison = poison->currentStacks;
    } else if (const auto* status = effectOn<battle::StatusChanged>(event, unit.id)) {
        const int n = status->currentValue;
        switch (status->type) {
            case battle::StatusType::Strength: unit.strength = n; break;
            case battle::StatusType::Dexterity: unit.dexterity = n; break;
            case battle::StatusType::Vulnerable: unit.vulnerable = n; break;
            case battle::StatusType::Weak: unit.weak = n; break;
            case battle::StatusType::Metallicize: unit.metallicize = n; break;
            case battle::StatusType::Barricade: unit.barricade = n != 0; break;
            case battle::StatusType::NoxiousFumes: unit.noxiousFumes = n; break;
        }
    }
}

}  // namespace

std::string phaseName(int phase_index) {
    return "第" + std::to_string(static_cast<std::int64_t>(phase_index) + 1) + "阶段";
}

IntentText describeIntent(const battle::EnemyIntent& intent,
                          battle::EntityId local_player_id,
                          bool cooperative) {
    using battle::EnemyIntentType;
    IntentText text;
    text.caption = friendlyActionName(intent.actionId);
    const std::string base = intent.amount ? std::to_string(*intent.amount) : "";
    if (intent.type == EnemyIntentType::Other) {
        text.description = text.caption + (base.empty() ? "" : " " + base);
        return text;
    }

    const bool attack = intent.type == EnemyIntentType::Attack;
    const auto& damage = intent.estimatedDamageByTarget;
    const bool show_targets = cooperative && intent.type != EnemyIntentType::Defend;
    const auto count = show_targets ? intent.targetIds.size() : damage.size();
    bool modified = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (i != 0) text.value += " / ";
        if (show_targets) {
            text.value += intent.targetIds[i] == local_player_id ? "你 " : "队友 ";
        }
        if (attack && i < damage.size()) {
            text.value += std::to_string(damage[i]);
            if (intent.amount && damage[i] != *intent.amount) modified = true;
        } else {
            text.value += base.empty() ? "?" : base;
        }
    }
    if (count == 0) text.value = base;
    if (modified) text.caption += "（原" + base + "）";

    const std::string verb =
        attack ? "攻击" : (intent.type == EnemyIntentType::Defend ? "格挡" : "施毒");
    text.description = verb + (text.value.empty() ? "" : " " + text.value) + " · " + text.caption;
    return text;
}

void enqueueBattleEvents(std::deque<BattleStep>& steps,
                         const std::vector<battle::BattleEvent>& events) {
    // The last step is always the tail to show with the authoritative snapshot.
    // Appending to it also handles a network update during playback.
    if (steps.empty()) steps.emplace_back();
    for (const auto& event : events) {
        if (const auto* action = std::get_if<battle::EnemyAction>(&event.data)) {
            steps.back().preview = *action;
            steps.emplace_back();
        }
        steps.back().events.push_back(event);
        if (const auto* end = std::get_if<battle::TurnEnded>(&event.data);
            end && end->phase == battle::BattlePhase::EnemyTurn) {
            steps.emplace_back();
        }
    }
}

void applyCombatDisplay(battle::BattleState& display, const BattleStep& step) {
    // Replay only visible deltas reported by the engine. Never evaluate effects,
    // draw cards or write back to the session during the animation.
    display.phase = battle::BattlePhase::EnemyTurn;
    for (const auto& event : step.events) {
        display.round = event.round;
        for (auto& player : display.players) {
            updateUnitDisplay(player.unit, event);
        }
        for (auto& enemy : display.enemies) {
            updateUnitDisplay(enemy.unit, event);
            if (const auto* phase = std::get_if<battle::EnemyPhaseChanged>(&event.data);
                phase && phase->enemyId == enemy.unit.id) {
                enemy.phaseIndex = phase->currentPhase;
            }
            if (const auto* change = std::get_if<battle::EnemyIntentChanged>(&event.data);
                change && change->enemyId == enemy.unit.id) {
                enemy.intent = change->intent;
            }
        }
    }
    // EnemyAction carries the definitive target, including a retarget after a KO.
    if (step.preview) {
        for (auto& enemy : display.enemies) {
            if (step.preview->enemyId == enemy.unit.id) enemy.intent = step.preview->intent;
        }
    }
}

}  // namespace ui
