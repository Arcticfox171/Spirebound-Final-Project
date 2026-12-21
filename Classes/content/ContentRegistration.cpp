#include "ContentRegistration.h"
#include "GameplayData.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace content {
namespace {

using battle::BattleState;
using battle::EntityId;
using battle::StatusType;
using Effects = std::vector<battle::BattleEffect>;

// 转换卡牌类别枚举
battle::CardType cardType(CardSpec::Kind kind) {
    switch (kind) {
        case CardSpec::Kind::Attack: return battle::CardType::Attack;
        case CardSpec::Kind::Skill:  return battle::CardType::Skill;
        case CardSpec::Kind::Power:  return battle::CardType::Power;
    }
    throw std::logic_error("Unknown card kind");
}

// 转换卡牌目标范围枚举（全体敌人无需指定单个目标，映射为 None）
battle::TargetType targetType(CardSpec::Target target) {
    switch (target) {
        case CardSpec::Target::Self:       return battle::TargetType::Self;
        case CardSpec::Target::OneEnemy:   return battle::TargetType::SingleEnemy;
        case CardSpec::Target::AllEnemies: return battle::TargetType::None;
    }
    throw std::logic_error("Unknown card target");
}

// 转换遗物触发时机枚举
battle::RelicTrigger relicTrigger(Relic::Trigger trigger) {
    switch (trigger) {
        case Relic::Trigger::BattleStart: return battle::RelicTrigger::BattleStarted;
        case Relic::Trigger::OpeningTurn: return battle::RelicTrigger::OpeningTurn;
        case Relic::Trigger::CardPlayed:  return battle::RelicTrigger::CardPlayed;
        case Relic::Trigger::TurnEnd:     return battle::RelicTrigger::TurnEnded;
        case Relic::Trigger::Victory:     return battle::RelicTrigger::Victory;
    }
    throw std::logic_error("Unknown relic trigger");
}

// 按实体 ID 查找玩家状态，未找到则抛出异常
const battle::PlayerState& playerById(const BattleState& state, EntityId id) {
    for (const auto& player : state.players) {
        if (player.unit.id == id) {
            return player;
        }
    }
    throw std::logic_error("Unknown player");
}

// 将内容层 Effect 转为战斗引擎 BattleEffect（来源由引擎填写，apply_dexterity 控制格挡是否叠加敏捷）
battle::BattleEffect toEffect(Effect effect, EntityId target, bool apply_dexterity) {
    const int n = effect.amount;
    switch (effect.kind) {
        case EffectKind::Damage:       return {battle::Damage{target, n}};
        case EffectKind::Block:        return {battle::GainBlock{target, n, apply_dexterity}};
        case EffectKind::Poison:       return {battle::ApplyPoison{target, n}};
        case EffectKind::RemovePoison: return {battle::RemovePoison{target, n}};
        case EffectKind::Draw:         return {battle::DrawCards{target, n}};
        case EffectKind::Heal:         return {battle::Heal{target, n}};
        case EffectKind::Energy:       return {battle::GainEnergy{target, n}};
        case EffectKind::Discard:      return {battle::DiscardRandomCards{target, n}};
        case EffectKind::Vulnerable:   return {battle::ApplyStatus{target, StatusType::Vulnerable, n}};
        case EffectKind::Weak:         return {battle::ApplyStatus{target, StatusType::Weak, n}};
        case EffectKind::Strength:     return {battle::ApplyStatus{target, StatusType::Strength, n}};
        case EffectKind::Dexterity:    return {battle::ApplyStatus{target, StatusType::Dexterity, n}};
        case EffectKind::Metallicize:  return {battle::ApplyStatus{target, StatusType::Metallicize, n}};
        case EffectKind::Barricade:    return {battle::ApplyStatus{target, StatusType::Barricade, n}};
        case EffectKind::NoxiousFumes: return {battle::ApplyStatus{target, StatusType::NoxiousFumes, n}};
    }
    throw std::logic_error("Unknown effect");
}

// 判断效果是否作用于敌方（其余如格挡、抽牌、增益等默认作用于玩家自身）
bool targetsEnemy(EffectKind kind) {
    return kind == EffectKind::Damage || kind == EffectKind::Poison ||
           kind == EffectKind::RemovePoison || kind == EffectKind::Vulnerable ||
           kind == EffectKind::Weak;
}

// 计算出牌产生的战斗效果列表（完成目标解析与全体敌人展开）
Effects cardEffects(const CardSpec& card, const BattleState& state, EntityId player_id,
                    std::optional<EntityId> target_id) {
    const auto& player = playerById(state, player_id);
    int poison = 0;
    if (card.target == CardSpec::Target::OneEnemy) {
        bool found = false;
        for (const auto& enemy : state.enemies) {
            if (enemy.unit.id == target_id && enemy.unit.hp > 0) {
                poison = enemy.unit.poison;
                found = true;
                break;
            }
        }
        if (!found) {
            throw std::logic_error("Missing enemy for " + card.id);
        }
    }

    // 巩固仅翻倍已有格挡，不重复叠加敏捷；混合牌中己方效果给自己、敌方效果给目标
    const bool apply_dexterity = card.id != "entrench" && card.id != "entrench+";
    Effects result;
    for (const auto& effect : card.play(player.unit.block, poison)) {
        if (!targetsEnemy(effect.kind)) {
            result.push_back(toEffect(effect, player_id, apply_dexterity));
        } else if (card.target == CardSpec::Target::AllEnemies) {
            // 多段群攻按段依次命中全部存活敌人，再进入下一段
            for (const auto& enemy : state.enemies) {
                if (enemy.unit.hp > 0) {
                    result.push_back(toEffect(effect, enemy.unit.id, false));
                }
            }
        } else {
            result.push_back(toEffect(effect, target_id.value(), false));
        }
    }
    return result;
}

// 将单张卡牌包装为战斗引擎定义并注册（按值捕获卡牌，不依赖外部对象生命周期）
void registerCard(battle::ContentRegistry& registry, const CardSpec& card) {
    auto generate = [card](const BattleState& state, EntityId player_id,
                           const battle::CardInstance&, std::optional<EntityId> target_id) {
        return cardEffects(card, state, player_id, target_id);
    };
    if (!registry.registerCard({card.id, card.name, card.description, cardType(card.kind),
                                card.cost, targetType(card.target), card.exhaust, generate})) {
        throw std::logic_error("Cannot register card: " + card.id);
    }
}

// 将遗物配置转为战斗引擎定义（事件归属由引擎派发，出牌计数已包含本次打出的攻击牌）
battle::RelicDefinition makeRelic(const Relic& relic, std::shared_ptr<const GameplayData> data) {
    auto generate = [relic, data](const BattleState& state, EntityId owner_id,
                                  const battle::BattleEvent& event) -> Effects {
        const auto& owner = playerById(state, owner_id);
        if (owner.unit.hp <= 0) {
            return {};
        }
        const CardSpec* card = nullptr;
        if (relic.trigger == Relic::Trigger::CardPlayed) {
            const auto* played = std::get_if<battle::CardPlayed>(&event.data);
            if (!played || played->playerId != owner_id) {
                return {};
            }
            card = data->findCard(played->card.definitionId);
            if (!card) {
                throw std::logic_error("Unknown played card: " + played->card.definitionId);
            }
        }
        const auto effect = relic.onEvent(relic.trigger, owner.unit.block, card,
                                          owner.attacksPlayedThisTurn);
        if (!effect) {
            return {};
        }
        return {toEffect(*effect, owner_id, false)};
    };
    return {relic.id, relic.name, relic.description, {relicTrigger(relic.trigger)}, generate};
}

// 将敌人配置转为战斗引擎定义（封装意图预告、行动执行与转阶段回调）
battle::EnemyDefinition makeEnemy(std::shared_ptr<const Enemy> enemy) {
    // 推算下一回合意图预告（伤害为 0 视为蓄力，玩家全灭视为待机）
    auto predict = [enemy](const BattleState& state, const battle::EnemyState& self)
        -> battle::EnemyIntent {
        // 玩家操作时预告敌人实际行动时的血量。敌方阶段的回调在中毒结算后执行，
        // 此时直接用当前血量，不能再扣一次。预告不提前触发转阶段或改变状态。
        const int action_hp = state.phase == battle::BattlePhase::PlayerTurn
                                  ? self.unit.hp - self.unit.poison
                                  : self.unit.hp;
        if (action_hp <= 0) {
            return {"poison_lethal", battle::EnemyIntentType::Other, {}};
        }
        const auto move = enemy->nextMove(action_hp, self.actionHistory);
        if (move.effect.kind != EffectKind::Damage) {
            throw std::logic_error("Unsupported enemy move: " + move.id);
        }
        if (move.effect.amount == 0) {
            return {move.id, battle::EnemyIntentType::Other, {}};
        }
        std::vector<bool> alive;
        for (const auto& player : state.players) {
            alive.push_back(player.unit.hp > 0);
        }
        const auto index = Enemy::nextPlayer(self.actionHistory, alive);
        if (!index) {
            return {"idle", battle::EnemyIntentType::Other, {}};
        }
        return {move.id, battle::EnemyIntentType::Attack,
                {state.players[*index].unit.id}, move.effect.amount};
    };

    // 按已确定的最终意图直接生成伤害效果（不再重新选目标或改写基础伤害）
    auto act = [](const BattleState&, const battle::EnemyState&,
                  const battle::EnemyIntent& intent) {
        Effects result;
        for (const auto target : intent.targetIds) {
            result.push_back({battle::Damage{target, intent.amount.value()}});
        }
        return result;
    };

    // 仅在第一阶段且存活时检测血量跨阈值转阶段，满足条件切换至阶段 1 并追加格挡
    auto transition = [enemy](const BattleState&, const battle::EnemyState& self,
                              int previous_hp) -> std::optional<battle::EnemyPhaseTransition> {
        if (self.phaseIndex != 0 || self.unit.hp <= 0) {
            return std::nullopt;
        }
        const int block = enemy->phaseBlock(previous_hp, self.unit.hp);
        if (block <= 0) {
            return std::nullopt;
        }
        return battle::EnemyPhaseTransition{1, {{battle::GainBlock{self.unit.id, block, false}}}};
    };
    return {enemy->id(), enemy->name(), enemy->maxHp(), predict, act, transition};
}

}  // namespace

// 遍历 GameplayData，依次注册全部卡牌（含升级版）、遗物、角色与敌人
battle::ContentRegistry makeContentRegistry(std::shared_ptr<const GameplayData> data) {
    if (!data) {
        throw std::invalid_argument("Missing gameplay data");
    }
    battle::ContentRegistry registry;
    for (const auto& card : data->cards()) {
        registerCard(registry, card);
        const auto* upgraded = data->findCard(card.id + "+");
        if (!upgraded) {
            throw std::logic_error("Missing upgrade: " + card.id);
        }
        registerCard(registry, *upgraded);
    }
    for (const auto& relic : data->relics()) {
        if (!registry.registerRelic(makeRelic(relic, data))) {
            throw std::logic_error("Cannot register relic: " + relic.id);
        }
    }
    for (const auto& hero : data->characters()) {
        if (!registry.registerCharacter({hero.id, hero.name, hero.description, hero.maxHp,
                                         hero.blockRetainPercent, hero.startingDeck(),
                                         {hero.starterRelic}})) {
            throw std::logic_error("Cannot register character: " + hero.id);
        }
    }
    for (const auto& enemy : data->enemies()) {
        if (!registry.registerEnemy(makeEnemy(enemy))) {
            throw std::logic_error("Cannot register enemy: " + enemy->id());
        }
    }
    return registry;
}

}  // namespace content
