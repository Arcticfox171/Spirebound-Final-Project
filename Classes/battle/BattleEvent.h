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

// 每次将一张牌移入弃牌堆都记录此事件，包括打出后弃置、效果随机弃置和回合末统一弃牌。
// 随机弃置按实际移入顺序记录，沿用效果来源。card 指被弃置的牌，可能与来源牌不同。
struct CardDiscarded {
    EntityId playerId = 0;
    CardInstance card;
};

struct CardExhausted {
    EntityId playerId = 0;
    CardInstance card;
};

// 能力牌效果已结算，原实例已进入 activePowers。此时不再记录弃置或消耗。
struct PowerActivated {
    EntityId playerId = 0;
    CardInstance card;
};

// 仅计数实际变化时记录，包括新回合清零。一次多段或群体攻击只增加一次。
struct AttackCountChanged {
    EntityId playerId = 0;
    int previousCount = 0;
    int currentCount = 0;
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
    int incomingDamage = 0;  // 应用状态修正后、扣除格挡前的单段伤害。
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

// 新增状态每次实际变化（含自然衰减）时记录。壁垒用 0 和 1 表示关闭和开启。
// 金属化获得格挡、毒雾施毒分别复用 BlockGained、PoisonChanged，来源为状态持有者。
struct StatusChanged {
    EntityId targetId = 0;
    StatusType type = StatusType::Strength;
    int previousValue = 0;
    int currentValue = 0;
};

struct RelicTriggered {
    EntityId ownerId = 0;
    RelicId relicId;
    std::uint64_t triggerSequence = 0;  // 导致触发的原始事件序号。
};

// 意图在有值与空值间切换，或 actionId、type、有序 targetIds、amount、estimatedDamageByTarget
// 任一变化时记录。仅某个目标的预估伤害变化也要记录。
// 行动前若更新预告，先记录该更新，再记录对应的 EnemyAction。
struct EnemyIntentChanged {
    EntityId enemyId = 0;  // 战斗内的单位 ID。
    std::optional<EnemyIntent> intent = std::nullopt;  // 变更后的意图。清除预告时为空。
};

struct EnemyAction {
    EntityId enemyId = 0;  // 战斗内的单位 ID。
    EnemyIntent intent;   // 本次行动实际采用的最终意图，随后按此结算效果。
};

// 敌人阶段写入后、追加效果生效前记录。格挡等变化仍使用各自的事件。
struct EnemyPhaseChanged {
    EntityId enemyId = 0;
    int previousPhase = 0;
    int currentPhase = 0;
};

struct UnitDied {
    EntityId unitId = 0;
};

// 胜利已确定，作为 Victory 遗物的原始触发事件。此时尚未完成战后回复。
struct VictoryDecided {};

// 终局的最后一条事件。调用方以同批提交的最终状态读取战后生命值。
struct BattleEnded {
    BattleOutcome outcome = BattleOutcome::Undecided;
};

using BattleEventData = std::variant<BattleStarted, TurnStarted, TurnEnded, CardDrawn,
                                    CardPlayed, CardDiscarded, CardExhausted, DeckShuffled,
                                    EnergyChanged, DamageDealt, BlockGained, BlockLost,
                                    HpLost, HpHealed, PoisonChanged, RelicTriggered,
                                    EnemyIntentChanged, EnemyAction, UnitDied, BattleEnded,
                                    PowerActivated, AttackCountChanged, StatusChanged,
                                    EnemyPhaseChanged, VictoryDecided>;

// 可独立复制的事件值，包含结算时的数据。网络同步按 revision 配对快照，按 sequence 播放。
// 建议使用显式事件类型名作为协议标识，避免依赖 variant 下标或对象内存布局。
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
