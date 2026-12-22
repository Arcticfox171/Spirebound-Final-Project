#include "ui/battle/BattlePresentation.h"

#include <algorithm>
#include <cstdint>
#include <limits>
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

void appendEffectGlossary(std::string& text, const std::string& source_description) {
    // Match only the card's own text. A definition may mention another effect.
    std::vector<const EffectHelp*> matches;
    for (const auto& effect : effectGlossary()) {
        if (source_description.find(effect.name) != std::string::npos) {
            matches.push_back(&effect);
        }
    }
    std::sort(matches.begin(), matches.end(), [&](const EffectHelp* a, const EffectHelp* b) {
        return source_description.find(a->name) < source_description.find(b->name);
    });
    for (const auto* effect : matches) {
        auto detail = effect->detail;
        detail.erase(std::remove(detail.begin(), detail.end(), '\n'), detail.end());
        text += "\n\n" + effect->name + "  ·  " + detail;
    }
}

std::string stripUpgradeSuffix(const std::string& id) {
    if (!id.empty() && id.back() == '+') {
        return id.substr(0, id.size() - 1);
    }
    return id;
}

void replaceFirst(std::string& text, const std::string& from, const std::string& to) {
    const auto pos = text.find(from);
    if (pos != std::string::npos) {
        text.replace(pos, from.size(), to);
    }
}

const battle::PlayerState* findPlayerById(const battle::BattleState& state,
                                          battle::EntityId player_id) {
    for (const auto& player : state.players) {
        if (player.unit.id == player_id) {
            return &player;
        }
    }
    return nullptr;
}

const battle::EnemyState* findTargetEnemy(const battle::BattleState& state,
                                          std::optional<battle::EntityId> target_enemy_id) {
    if (target_enemy_id.has_value()) {
        for (const auto& enemy : state.enemies) {
            if (enemy.unit.id == *target_enemy_id && enemy.unit.hp > 0) {
                return &enemy;
            }
        }
    }
    for (const auto& enemy : state.enemies) {
        if (enemy.unit.hp > 0) {
            return &enemy;
        }
    }
    return nullptr;
}

std::string formatDamageBreakdown(const std::string& base_label, int base_damage, int actual_damage,
                                  int hits, const battle::UnitState& source,
                                  const battle::UnitState& target) {
    std::string line = base_label + " " + std::to_string(base_damage);
    if (base_damage > 0) {
        if (source.strength > 0) {
            line += " + 力量 " + std::to_string(source.strength);
        }
        if (source.weak > 0) {
            line += "，自身虚弱 -25%";
        }
        if (target.vulnerable > 0) {
            line += "，目标易伤 +25%";
        }
    }
    line += " → 实际 ";
    if (hits > 1) {
        line += std::to_string(actual_damage) + "×" + std::to_string(hits) + " = " +
                std::to_string(actual_damage * hits) + " 点伤害";
    } else {
        line += std::to_string(actual_damage) + " 点伤害";
    }
    return line;
}

CardValueTrend resolveTrend(bool has_buff, bool has_debuff) {
    if (has_buff && has_debuff) return CardValueTrend::Mixed;
    if (has_buff) return CardValueTrend::Buffed;
    if (has_debuff) return CardValueTrend::Debuffed;
    return CardValueTrend::Normal;
}

}  // namespace

const std::vector<EffectHelp>& effectGlossary() {
    static const std::vector<EffectHelp> effects = {
        {"易伤", "受到的攻击伤害增加 25%。\n层数表示剩余回合，自身回合结束时减 1。"},
        {"虚弱", "造成的攻击伤害降低 25%。\n层数表示剩余回合，自身回合结束时减 1。"},
        {"中毒", "自身回合开始时，按层数扣除生命，无视格挡。\n结算后减少 1 层。"},
        {"力量", "每点力量使每段攻击的基础伤害增加 1 点。\n可以叠加，持续至战斗结束。"},
        {"敏捷", "每点敏捷使卡牌直接提供的格挡增加 1 点。\n格挡翻倍时不再加成。"},
        {"格挡", "先抵消攻击伤害，剩余伤害扣除生命。\n自身回合开始时通常清空格挡。"},
        {"金属化", "自身回合结束时，每层获得 1 点格挡。\n可以叠加，持续至战斗结束。"},
        {"许愿", "获得 2 层金属化和 1 点力量。\n升级后获得 3 层金属化和 1 点力量。"},
        {"壁垒", "自身回合开始时保留全部格挡。\n持续至战斗结束。"},
        {"毒雾", "自身回合开始时，对全体敌人施加中毒。\n每层毒雾施加 1 层中毒。"},
        {"消耗", "打出后进入消耗堆。\n本场战斗不会再洗回抽牌堆。"},
        {"能量", "卡牌左上角的数字是出牌需要的能量。\n每回合开始时重置为基础值。"},
    };
    return effects;
}

std::string explainCardEffects(const std::string& description) {
    std::string text = description;
    appendEffectGlossary(text, description);
    return text;
}

int previewAttackDamage(int base_damage, const battle::UnitState& source,
                        const battle::UnitState& target) {
    if (base_damage <= 0) {
        return 0;
    }
    const int percent = 100 - (source.weak > 0 ? 25 : 0) + (target.vulnerable > 0 ? 25 : 0);
    const auto adjusted =
        (static_cast<std::int64_t>(base_damage) + source.strength) * percent / 100;
    return static_cast<int>(
        std::clamp<std::int64_t>(adjusted, 0, std::numeric_limits<int>::max()));
}

int previewCardBlock(int base_block, const battle::UnitState& player, bool apply_dexterity) {
    if (base_block <= 0) {
        return 0;
    }
    const auto adjusted =
        static_cast<std::int64_t>(base_block) + (apply_dexterity ? player.dexterity : 0);
    return static_cast<int>(
        std::clamp<std::int64_t>(adjusted, 0, std::numeric_limits<int>::max()));
}

CardPreview previewCard(const content::CardSpec& card, const battle::BattleState& state,
                        battle::EntityId player_id,
                        std::optional<battle::EntityId> target_enemy_id) {
    CardPreview result;
    result.description = card.description;
    result.tooltip = explainCardEffects(card.description);

    const auto* player = findPlayerById(state, player_id);
    if (player == nullptr) {
        return result;
    }

    const auto* target_enemy =
        card.target == content::CardSpec::Target::OneEnemy
            ? findTargetEnemy(state, target_enemy_id)
            : nullptr;
    const battle::UnitState neutral_target{};
    const battle::UnitState& target_unit =
        target_enemy != nullptr ? target_enemy->unit : neutral_target;
    const int target_poison = target_enemy != nullptr ? target_enemy->unit.poison : 0;

    const std::string base_id = stripUpgradeSuffix(card.id);
    const bool upgraded = !card.id.empty() && card.id.back() == '+';
    const auto effects = card.play(player->unit.block, target_poison);

    std::string breakdown;

    if (base_id == "body_slam") {
        const int base_dmg = player->unit.block;
        const int actual_dmg = previewAttackDamage(base_dmg, player->unit, target_unit);
        result.description =
            "造成等于自身格挡的伤害（当前" + std::to_string(actual_dmg) + "点）。";
        result.targetSummary = "预计造成 " + std::to_string(actual_dmg) + " 点伤害";
        breakdown = "当前计算：" +
                    formatDamageBreakdown("当前格挡", base_dmg, actual_dmg, 1, player->unit,
                                          target_unit);
        if (actual_dmg > base_dmg) {
            result.trend = CardValueTrend::Buffed;
        } else if (actual_dmg < base_dmg) {
            result.trend = CardValueTrend::Debuffed;
        } else {
            result.trend = actual_dmg > 0 ? CardValueTrend::Mixed : CardValueTrend::Normal;
        }
    } else if (base_id == "entrench") {
        const int gained = player->unit.block;
        result.description = "使当前格挡翻倍（当前+" + std::to_string(gained) + "点）。";
        breakdown = "当前计算：当前格挡 " + std::to_string(gained) + " → 额外获得 " +
                    std::to_string(gained) + " 点格挡（不叠加敏捷）";
        result.trend = gained > 0 ? CardValueTrend::Mixed : CardValueTrend::Normal;
    } else if (base_id == "catalyst") {
        const int added = (!effects.empty() && effects.front().kind == content::EffectKind::Poison)
                              ? effects.front().amount
                              : 0;
        if (target_poison > 0 && added > 0) {
            const int total = target_poison + added;
            result.description = (upgraded ? "使中毒层数变为3倍（+" : "使中毒层数翻倍（+") +
                                 std::to_string(added) + "→" + std::to_string(total) +
                                 "层）。消耗。";
            result.targetSummary = "预计追加 " + std::to_string(added) + " 层中毒（共 " +
                                   std::to_string(total) + " 层）";
            breakdown = "当前计算：目标当前 " + std::to_string(target_poison) + " 层中毒 → 追加 " +
                        std::to_string(added) + " 层（共 " + std::to_string(total) + " 层）";
            result.trend = CardValueTrend::Buffed;
        } else {
            result.targetSummary = "目标当前未中毒，无额外中毒层数";
        }
    } else if (base_id == "bane") {
        const int base_dmg = !effects.empty() ? effects.front().amount : (upgraded ? 10 : 7);
        const int actual_dmg = previewAttackDamage(base_dmg, player->unit, target_unit);
        const bool poisoned = target_poison > 0;
        const int hits = poisoned ? 2 : 1;
        if (poisoned) {
            result.description =
                "目标已中毒：造成两次" + std::to_string(actual_dmg) + "点伤害。";
            result.targetSummary = "预计造成 " + std::to_string(actual_dmg * 2) + " 点伤害（" +
                                   std::to_string(actual_dmg) + "×2，目标已中毒）";
        } else {
            result.description = "造成" + std::to_string(actual_dmg) +
                                 "点伤害，目标中毒时追加" + std::to_string(actual_dmg) + "点。";
            result.targetSummary = "预计造成 " + std::to_string(actual_dmg) + " 点伤害";
        }
        if (actual_dmg != base_dmg || poisoned || player->unit.strength > 0 ||
            player->unit.weak > 0 || target_unit.vulnerable > 0) {
            breakdown = "当前计算：" +
                        formatDamageBreakdown("基础", base_dmg, actual_dmg, hits, player->unit,
                                              target_unit);
            if (poisoned) {
                breakdown += "（目标已中毒，触发追加段）";
            }
        }
        result.trend = resolveTrend(actual_dmg > base_dmg || poisoned, actual_dmg < base_dmg);
    } else {
        int base_block = 0;
        int base_damage = 0;
        int damage_hits = 0;
        int poison_amount = 0;
        int vulnerable_amount = 0;
        int weak_amount = 0;
        for (const auto& effect : effects) {
            switch (effect.kind) {
                case content::EffectKind::Block:
                    base_block = effect.amount;
                    break;
                case content::EffectKind::Damage:
                    base_damage = effect.amount;
                    ++damage_hits;
                    break;
                case content::EffectKind::Poison:
                    poison_amount += effect.amount;
                    break;
                case content::EffectKind::Vulnerable:
                    vulnerable_amount += effect.amount;
                    break;
                case content::EffectKind::Weak:
                    weak_amount += effect.amount;
                    break;
                default:
                    break;
            }
        }

        bool has_buff = false;
        bool has_debuff = false;
        std::vector<std::string> calc_parts;
        std::vector<std::string> summary_parts;

        if (base_block > 0) {
            const int actual_block = previewCardBlock(base_block, player->unit, true);
            replaceFirst(result.description, std::to_string(base_block) + "点格挡",
                         std::to_string(actual_block) + "点格挡");
            if (actual_block > base_block) has_buff = true;
            if (actual_block < base_block) has_debuff = true;
            if (actual_block != base_block || player->unit.dexterity > 0) {
                calc_parts.push_back("基础格挡 " + std::to_string(base_block) + " + 敏捷 " +
                                     std::to_string(player->unit.dexterity) + " → " +
                                     std::to_string(actual_block) + " 点格挡");
            }
            if (card.target == content::CardSpec::Target::OneEnemy) {
                summary_parts.push_back("获得 " + std::to_string(actual_block) + " 点格挡");
            }
        }

        if (damage_hits > 0 && base_damage > 0) {
            if (card.target == content::CardSpec::Target::AllEnemies) {
                std::vector<int> per_enemy;
                for (const auto& enemy : state.enemies) {
                    if (enemy.unit.hp > 0) {
                        per_enemy.push_back(
                            previewAttackDamage(base_damage, player->unit, enemy.unit));
                    }
                }
                if (per_enemy.empty()) {
                    per_enemy.push_back(
                        previewAttackDamage(base_damage, player->unit, neutral_target));
                }
                bool all_same = true;
                for (int dmg : per_enemy) {
                    if (dmg != per_enemy.front()) all_same = false;
                    if (dmg > base_damage) has_buff = true;
                    if (dmg < base_damage) has_debuff = true;
                }
                std::string dmg_text;
                if (all_same) {
                    dmg_text = std::to_string(per_enemy.front());
                } else {
                    for (std::size_t i = 0; i < per_enemy.size(); ++i) {
                        if (i > 0) dmg_text += "/";
                        dmg_text += std::to_string(per_enemy[i]);
                    }
                }
                replaceFirst(result.description, std::to_string(base_damage) + "点伤害",
                             dmg_text + "点伤害");
                if (!all_same) {
                    std::string detail = "各目标每段 " + dmg_text + " 点";
                    if (damage_hits > 1) {
                        detail += "（共 " + std::to_string(damage_hits) + " 段）";
                    }
                    calc_parts.push_back(detail);
                } else if (per_enemy.front() != base_damage || player->unit.strength > 0 ||
                           player->unit.weak > 0) {
                    const battle::UnitState* sample_target = &neutral_target;
                    for (const auto& enemy : state.enemies) {
                        if (enemy.unit.hp > 0) {
                            sample_target = &enemy.unit;
                            break;
                        }
                    }
                    calc_parts.push_back(formatDamageBreakdown(
                        "基础伤害", base_damage, per_enemy.front(), damage_hits, player->unit,
                        *sample_target));
                }
            } else {
                const int actual_dmg = previewAttackDamage(base_damage, player->unit, target_unit);
                replaceFirst(result.description, std::to_string(base_damage) + "点伤害",
                             std::to_string(actual_dmg) + "点伤害");
                if (actual_dmg > base_damage) has_buff = true;
                if (actual_dmg < base_damage) has_debuff = true;
                if (actual_dmg != base_damage || player->unit.strength > 0 ||
                    player->unit.weak > 0 || target_unit.vulnerable > 0) {
                    calc_parts.push_back(formatDamageBreakdown(
                        base_block > 0 ? "基础伤害" : "基础", base_damage, actual_dmg, damage_hits,
                        player->unit, target_unit));
                }
                if (damage_hits > 1) {
                    summary_parts.push_back("造成 " + std::to_string(actual_dmg * damage_hits) +
                                            " 点伤害（" + std::to_string(actual_dmg) + "×" +
                                            std::to_string(damage_hits) + "）");
                } else {
                    summary_parts.push_back("造成 " + std::to_string(actual_dmg) + " 点伤害");
                }
            }
        }

        if (card.target == content::CardSpec::Target::OneEnemy) {
            if (poison_amount > 0) {
                summary_parts.push_back("施加 " + std::to_string(poison_amount) + " 层中毒");
            }
            if (vulnerable_amount > 0) {
                summary_parts.push_back("施加 " + std::to_string(vulnerable_amount) + " 层易伤");
            }
            if (weak_amount > 0) {
                summary_parts.push_back("施加 " + std::to_string(weak_amount) + " 层虚弱");
            }
        }

        if (!calc_parts.empty()) {
            breakdown = "当前计算：";
            for (std::size_t i = 0; i < calc_parts.size(); ++i) {
                if (i > 0) breakdown += "；";
                breakdown += calc_parts[i];
            }
        }
        if (!summary_parts.empty()) {
            result.targetSummary = "预计";
            for (std::size_t i = 0; i < summary_parts.size(); ++i) {
                if (i > 0) result.targetSummary += "，";
                result.targetSummary += summary_parts[i];
            }
        }
        result.trend = resolveTrend(has_buff, has_debuff);
    }

    result.tooltip = result.description;
    if (!breakdown.empty()) {
        result.tooltip += "\n\n" + breakdown;
    }
    appendEffectGlossary(result.tooltip, card.description);
    return result;
}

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
