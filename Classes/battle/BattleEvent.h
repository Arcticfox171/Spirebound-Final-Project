#pragma once

#include "BattleState.h"
#include "BattleTypes.h"

#include <cstdint>
#include <optional>
#include <variant>

namespace battle {

struct BattleStarted {};

struct TurnStarted {
    EntityId unitId = 0;
    BattlePhase phase = BattlePhase::PlayerTurn;
};

struct TurnEnded {
    EntityId unitId = 0;
    BattlePhase phase = BattlePhase::PlayerTurn;
};

struct CardDrawn {
    EntityId playerId = 0;
    CardInstance card;
};

struct CardPlayed {
    EntityId playerId = 0;
    CardInstance card;
    std::optional<EntityId> targetId = std::nullopt;  // 已解析的目标。Self 对应出牌玩家。
};

struct CardDiscarded {
    EntityId playerId = 0;
    CardInstance card;
};

struct CardExhausted {
    EntityId playerId = 0;
    CardInstance card;
};

struct DeckShuffled {
    EntityId playerId = 0;
    std::uint64_t cardCount = 0;  // 本次洗牌后抽牌堆中的卡牌数量。
};

struct EnergyChanged {
    EntityId playerId = 0;
    int previousEnergy = 0;
    int currentEnergy = 0;
};

struct DamageDealt {
    EntityId targetId = 0;
    int incomingDamage = 0;  // 普通伤害结算前的数值。
    int blockAbsorbed = 0;   // 格挡实际吸收并扣除的数值。
    int hpLost = 0;          // 生命实际扣除的数值，至多为目标结算前的生命值。
    // 实际生效的伤害为 blockAbsorbed + hpLost。
    // 由本次伤害引起的格挡与生命变化集中记录在此事件。
};

struct BlockGained {
    EntityId targetId = 0;
    int amount = 0;  // 实际增加的格挡。
};

struct BlockLost {
    EntityId targetId = 0;
    int amount = 0;  // 对应单位回合开始应用保留比例后实际减少的格挡，有减少时记录。
};

enum class HpLossCause {
    Direct,
    Poison
};

struct HpLost {
    EntityId targetId = 0;
    int amount = 0;  // 无视格挡的结算实际扣除的生命值。
    HpLossCause cause = HpLossCause::Direct;
};

struct HpHealed {
    EntityId targetId = 0;
    int amount = 0;  // 实际恢复的生命值。
};

struct PoisonChanged {
    EntityId targetId = 0;
    int previousStacks = 0;
    int currentStacks = 0;
};

struct RelicTriggered {
    EntityId ownerId = 0;
    RelicId relicId;
    std::uint64_t triggerSequence = 0;  // 导致触发的原始事件序号。
};

// 意图在有值与空值间切换，或 actionId、type、有序 targetIds、amount 任一变化时记录。
// 行动前若更新预告，先记录该更新，再记录对应的 EnemyAction。
struct EnemyIntentChanged {
    EntityId enemyId = 0;  // 战斗内的单位 ID。
    std::optional<EnemyIntent> intent = std::nullopt;  // 变更后的意图。清除预告时为空。
};

struct EnemyAction {
    EntityId enemyId = 0;  // 战斗内的单位 ID。
    EnemyIntent intent;   // 本次行动实际采用的最终意图，随后按此结算效果。
};

struct UnitDied {
    EntityId unitId = 0;
};

struct BattleEnded {
    BattleOutcome outcome = BattleOutcome::Undecided;
};

using BattleEventData = std::variant<BattleStarted, TurnStarted, TurnEnded, CardDrawn,
                                    CardPlayed, CardDiscarded, CardExhausted, DeckShuffled,
                                    EnergyChanged, DamageDealt, BlockGained, BlockLost,
                                    HpLost, HpHealed, PoisonChanged, RelicTriggered,
                                    EnemyIntentChanged, EnemyAction, UnitDied, BattleEnded>;

// 可独立复制的事件值，包含结算时的数据。
struct BattleEvent {
    std::uint64_t sequence = 0;  // 单场从 1 开始按结算顺序连续递增，失败操作不消耗序号。
    std::uint64_t revision = 0;  // 所属成功操作的最终版本。同批事件共用版本号。
    std::uint32_t round = 0;     // 事件产生时的回合号。一批事件可跨回合。
    // 来源单位适用时填写。洗牌和中毒结算等系统事件可省略来源。
    std::optional<EntityId> sourceId = std::nullopt;
    std::optional<CardInstanceId> sourceCardInstanceId = std::nullopt;  // 直接源于卡牌时填写。
    std::optional<RelicId> sourceRelicId = std::nullopt;                // 直接源于遗物时填写。
    BattleEventData data;
};

}  // namespace battle
