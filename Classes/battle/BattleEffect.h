#pragma once

#include "BattleTypes.h"

#include <optional>
#include <variant>

namespace battle {

// 数量须为非负值，零表示无变化。目标须引用本场相应类型的单位。
// 效果逐项生效。执行时目标已死亡的效果跳过。
struct Damage {
    EntityId targetId = 0;
    int amount = 0;  // 先扣格挡，再扣生命值。
};

struct GainBlock {
    EntityId targetId = 0;
    int amount = 0;
};

struct LoseHp {
    EntityId targetId = 0;
    int amount = 0;  // 直接扣生命值，格挡保持原值。
};

struct Heal {
    EntityId targetId = 0;
    int amount = 0;  // 恢复至多到 maxHp。
};

struct ApplyPoison {
    EntityId targetId = 0;
    int stacks = 0;
};

struct RemovePoison {
    EntityId targetId = 0;
    int stacks = 0;  // 至多移除目标当前拥有的层数。
};

struct DrawCards {
    EntityId targetId = 0;  // 玩家 ID。
    int count = 0;
};

struct GainEnergy {
    EntityId targetId = 0;  // 玩家 ID。
    int amount = 0;
};

using BattleEffectData = std::variant<Damage, GainBlock, LoseHp, Heal,
                                      ApplyPoison, RemovePoison, DrawCards, GainEnergy>;

struct BattleEffect {
    BattleEffectData data;
    // 可指定战斗内的来源单位。省略时使用出牌者、行动敌人或遗物持有者。
    std::optional<EntityId> sourceId = std::nullopt;
};

}  // namespace battle
