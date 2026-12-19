#include "Relic.h"
#include "Card.h"

namespace content {

// 依次校验触发时机、指定卡牌和无格挡条件，全部满足时返回遗物效果
std::optional<Effect> Relic::onEvent(Trigger event, int block, const std::string& card_id) const {
    if (event != trigger) {
        return std::nullopt;
    }
    if (event == Trigger::CardPlayed && card_id != requiredCard) {
        return std::nullopt;
    }
    if (requiresNoBlock && block != 0) {
        return std::nullopt;
    }
    return effect;
}

// 创建并返回游戏内全部内置遗物配置
std::vector<Relic> createRelics() {
    using Trigger = Relic::Trigger;
    return {
        // 角色初始遗物
        {kSporeVial, "孢子瓶", "战斗开始时，对所有存活敌人施加2层中毒。",
         Trigger::BattleStart, {EffectKind::Poison, 2}, ""},
        {kGuardRivet, "护盾铆钉", "每打出一张防御，额外获得3点格挡。",
         Trigger::CardPlayed, {EffectKind::Block, 3}, kDefend},

        // 公共奖励遗物
        {"reserve_plating", "奥利哈钢", "回合结束时若没有格挡，获得6点格挡。",
         Trigger::TurnEnd, {EffectKind::Block, 6}, "", true}
    };
}

}  // namespace content
