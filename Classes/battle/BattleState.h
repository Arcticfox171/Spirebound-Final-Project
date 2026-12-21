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
    // 自身回合开始时保留的基础格挡百分比，范围为 [0, 100]。
    // 0 清除全部格挡，100 保留全部格挡，其余按比例保留并向下取整。
    int blockRetainPercent = 0;

    // 以下为本场当前值，数值非负，0 或 false 表示未生效。叠加和衰减方案见 BattleEngine.h。
    int strength = 0;        // 力量，攻击伤害加值。
    int dexterity = 0;       // 敏捷，格挡加值。
    int vulnerable = 0;      // 易伤，建议表示受到额外攻击伤害的剩余回合数。
    int weak = 0;            // 虚弱，建议表示攻击伤害降低的剩余回合数。
    int metallicize = 0;     // 金属化，自身回合结束时获得的格挡量。
    bool barricade = false;  // 壁垒，生效时保留全部格挡，不改写基础比例。
    int noxiousFumes = 0;    // 毒雾，仅玩家使用，自身回合开始时对每名存活敌人施加的中毒层数。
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
    // 能力区按生效顺序保存原实例，与手牌及三个牌堆互斥，不参与洗牌。
    // 实际加成以 unit 的状态为准。未打出的能力牌仍可正常弃置、洗回和抽取。
    std::vector<CardInstance> activePowers;
    int attacksPlayedThisTurn = 0;  // 本玩家本回合累计打出的攻击牌数，含刚打出的攻击牌。
};

enum class EnemyIntentType {
    Attack,
    Defend,
    ApplyPoison,
    Other
};

// 内容定义提供基础意图，引擎补全伤害预估。行动前重新计算意图。
struct EnemyIntent {
    std::string actionId;  // 同一敌人定义内稳定的行动标识，供行动回调与历史使用。
    EnemyIntentType type = EnemyIntentType::Other;
    std::vector<EntityId> targetIds;  // 预告中的目标，按内容指定的顺序排列。
    // 与 type 对应的可选基础数值。攻击时表示每段应用状态修正和格挡前的基础伤害。
    std::optional<int> amount = std::nullopt;
    // 当 type 为 Attack 且 amount 有值时，预估列表与 targetIds 等长、同序，否则为空。
    // 第 i 项为引擎按敌人和 targetIds[i] 的当前状态修正后、扣除格挡前的单段预估伤害。
    // 0 是有效预估值。实际扣血量以结算时的 DamageDealt::hpLost 为准。
    std::vector<int> estimatedDamageByTarget = {};
};

struct EnemyState {
    UnitState unit;
    EnemyId definitionId;
    std::optional<EnemyIntent> intent = std::nullopt;  // 死亡或完成本轮行动后清除待执行意图。
    std::vector<std::string> actionHistory;  // 只在实际结算行动后追加 actionId，按执行顺序保存。
    int phaseIndex = 0;  // 本敌人实例的阶段，初始为 0，由转阶段回调推进，与全局 BattlePhase 无关。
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
