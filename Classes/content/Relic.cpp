#include "Relic.h"
#include "Card.h"

#include <stdexcept>

namespace content {

// 校验输入非负，按触发时机、无格挡要求及每 3 张攻击牌计数判断是否返回遗物效果
std::optional<Effect> Relic::onEvent(Trigger event, int block, const CardSpec* card,
                                     int attacks_played) const {
    if (block < 0 || attacks_played < 0) {
        throw std::invalid_argument("Negative relic input");
    }
    if (event != trigger || (requiresNoBlock && block != 0)) {
        return std::nullopt;
    }
    if (event == Trigger::CardPlayed) {
        if (!card || card->kind != CardSpec::Kind::Attack ||
            attacks_played == 0 || attacks_played % 3 != 0) {
            return std::nullopt;
        }
    }
    return effect;
}

// 创建并返回游戏内全部内置遗物配置
std::vector<Relic> createRelics() {
    using Trigger = Relic::Trigger;
    return {
        // 角色初始遗物
        {kBurningBlood, "燃烧之血", "胜利后回复6点生命。",
         Trigger::Victory, {EffectKind::Heal, 6}},
        {kRingOfTheSnake, "蛇之戒指", "首回合额外抽2张牌。",
         Trigger::OpeningTurn, {EffectKind::Draw, 2}},

        // 公共奖励遗物
        {"vajra", "金刚杵", "战斗开始时获得1点力量。",
         Trigger::BattleStart, {EffectKind::Strength, 1}},
        {"anchor", "锚", "首回合获得10点格挡。",
         Trigger::OpeningTurn, {EffectKind::Block, 10}},
        {"lantern", "灯笼", "首回合获得1点能量。",
         Trigger::OpeningTurn, {EffectKind::Energy, 1}},
        {"kunai", "苦无", "每回合每打出3张攻击牌，获得1点敏捷。",
         Trigger::CardPlayed, {EffectKind::Dexterity, 1}},
        {"ornamental_fan", "精致折扇", "每回合每打出3张攻击牌，获得4点格挡。",
         Trigger::CardPlayed, {EffectKind::Block, 4}},
        {"shuriken", "手里剑", "每回合每打出3张攻击牌，获得1点力量。",
         Trigger::CardPlayed, {EffectKind::Strength, 1}},
        {kOrichalcum, "奥利哈钢", "回合结束时若没有格挡，获得6点格挡。",
         Trigger::TurnEnd, {EffectKind::Block, 6}, true}
    };
}

}  // namespace content
