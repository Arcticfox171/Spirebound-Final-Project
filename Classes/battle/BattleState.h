#pragma once

#include "BattleConfig.h"
#include "BattleTypes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace battle {

struct CardInstance {
    CardInstanceId id = 0;
    CardId definitionId;
};

struct UnitState {
    EntityId id = 0;
    int hp = 0;          // 为 0 表示死亡。
    int maxHp = 0;
    int block = 0;       // 普通伤害优先消耗格挡。
    int poison = 0;      // 单位自身回合开始时按层数失去生命，再减少一层。
    // 自身回合开始时保留的格挡百分比，范围为 [0, 100]。
    // 0 清除全部格挡，100 保留全部格挡，其余按比例保留并向下取整。
    int blockRetainPercent = 0;
};

struct PlayerState {
    UnitState unit;
    CharacterId characterId;
    int energy = 0;
    bool turnEnded = false;  // 当前玩家阶段是否已提交 EndTurn。
    std::vector<RelicId> relics;
    std::vector<CardInstance> drawPile;      // 非空时 back() 为下一张抽到的牌。
    std::vector<CardInstance> hand;
    std::vector<CardInstance> discardPile;
    std::vector<CardInstance> exhaustPile;
};

enum class EnemyIntentType {
    Attack,
    Defend,
    ApplyPoison,
    Other
};

// 敌人的当前行动预告，由内容定义生成。最终效果以行动前重新计算的意图为准。
struct EnemyIntent {
    std::string actionId;  // 同一敌人定义内稳定的行动标识，供行动回调与历史使用。
    EnemyIntentType type = EnemyIntentType::Other;
    std::vector<EntityId> targetIds;  // 预告中的目标，按内容指定的顺序排列。
    // 与 type 对应的可选基础数值。攻击时表示每次命中结算格挡前的伤害。
    std::optional<int> amount = std::nullopt;
};

struct EnemyState {
    UnitState unit;
    EnemyId definitionId;
    std::optional<EnemyIntent> intent = std::nullopt;  // 死亡或完成本轮行动后清除待执行意图。
    std::vector<std::string> actionHistory;  // 只在实际结算行动后追加 actionId，按执行顺序保存。
};

// 用于显示和网络同步的独立值快照。仅含战斗数据，恢复引擎还需要随机数等内部状态。
// 玩家和敌人均按配置顺序保留，死亡后仍可按原 ID 查询。
struct BattleState {
    BattleRules rules;
    std::uint32_t round = 0;        // 开战后从 1 开始。共同玩家阶段与随后敌方阶段共用该回合号。
    std::uint64_t revision = 0;     // 开战及每个成功玩家操作各加一，包含各自的自动结算。
    BattlePhase phase = BattlePhase::NotStarted;
    BattleOutcome outcome = BattleOutcome::Undecided;
    std::vector<PlayerState> players;
    std::vector<EnemyState> enemies;
};

}  // namespace battle
