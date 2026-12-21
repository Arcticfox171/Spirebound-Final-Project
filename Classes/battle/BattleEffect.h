#pragma once

#include "BattleTypes.h"

#include <optional>
#include <variant>

namespace battle {

// 内容只提供基础值，通用状态修正由引擎统一计算。数量须非负，零表示无变化。
// 效果按返回顺序逐项生效。目标须引用本场相应类型的单位，执行时目标已死亡则跳过。
// 非法来源、目标、类型、数值或溢出均使整次操作以 InvalidContent 回滚，详见
// BattleResult。
struct Damage {
  EntityId targetId = 0;
  int amount = 0; // 单段基础伤害。状态修正后先扣格挡，再扣生命值。
};

struct GainBlock {
  EntityId targetId = 0;
  int amount = 0;
  bool applyDexterity = true;
};

struct LoseHp {
  EntityId targetId = 0;
  int amount = 0; // 直接扣生命值，格挡保持原值。
};

struct Heal {
  EntityId targetId = 0;
  int amount = 0; // 恢复至多到 maxHp。
};

struct ApplyPoison {
  EntityId targetId = 0;
  int stacks = 0;
};

struct RemovePoison {
  EntityId targetId = 0;
  int stacks = 0; // 至多移除目标当前拥有的层数。
};

struct DrawCards {
  EntityId targetId = 0; // 玩家 ID。
  int count = 0;
};

struct GainEnergy {
  EntityId targetId = 0; // 玩家 ID。
  int amount = 0;        // 在当前能量上增加，首回合遗物的额外能量也使用此效果。
};

// 施加一种状态。数值表示新增点数、层数或回合数，壁垒用正值表示开启。
// 毒雾仅可指定玩家。零值、重复开启壁垒等未改变状态的情况不产生 StatusChanged。
struct ApplyStatus {
  EntityId targetId = 0;
  StatusType type = StatusType::Strength;
  int amount = 0;
};

// 自动弃牌，以执行到此效果时的手牌为准，包含前序效果刚抽到的牌，不含正在打出的牌。
// 从剩余手牌中等概率、不放回地选取实例，同一 CardId 的不同实例可分别选中。
// 每次选中即从手牌移出并追加到弃牌堆，记录一条
// CardDiscarded，保留其余手牌的相对顺序。
// 手牌不足时全部弃置，空手牌时无操作。建议全弃时按手牌原顺序移入，不消耗随机数。
// 部分弃置与洗牌共用引擎的确定性随机数流及整数取样规则，失败时一并回滚。
struct DiscardRandomCards {
  EntityId targetId = 0; // 玩家 ID。
  int amount = 0;        // 要弃置的张数，无需提交选牌命令。
};

using BattleEffectData =
    std::variant<Damage, GainBlock, LoseHp, Heal, ApplyPoison, RemovePoison,
                 DrawCards, GainEnergy, ApplyStatus, DiscardRandomCards>;

struct BattleEffect {
  BattleEffectData data;
  // 可指定战斗内的来源单位。省略时使用出牌者、行动或转阶段的敌人、遗物持有者。
  std::optional<EntityId> sourceId = std::nullopt;
};

} // namespace battle
