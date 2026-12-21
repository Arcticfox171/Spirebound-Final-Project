#pragma once

#include <cstdint>
#include <string>

namespace battle {

// 单场战斗内的单位 ID。所有玩家与敌人的 ID 互不重复，0 表示无效 ID。
using EntityId = std::uint32_t;

// 内容注册时使用的卡牌定义 ID。同种卡牌的所有实例共享该 ID。
using CardId = std::string;
// 单场战斗内每张实际卡牌的唯一 ID。0 表示无效 ID。
using CardInstanceId = std::uint64_t;

// 角色、敌人和遗物各自在对应注册表中使用的定义 ID。
using CharacterId = std::string;
using EnemyId = std::string;
using RelicId = std::string;

enum class BattlePhase {
    NotStarted,
    PlayerTurn,  // 所有存活且未结束回合的玩家均可操作。
    EnemyTurn,   // 引擎按配置顺序自动结算存活敌人。
    Finished
};

enum class BattleOutcome {
    Undecided,
    Victory,
    Defeat
};

enum class CardType {
    Attack,  // 攻击牌。每打出一张计一次攻击，与目标数和命中段数无关。
    Skill,   // 技能牌。不计攻击，与攻击牌一样按 exhaust 决定打出后的去向。
    Power    // 能力牌。不计攻击，生效后留在持有者的能力区，直至本场结束。
};

// ApplyStatus 和 StatusChanged 共用的状态标识。中毒沿用独立的效果与事件。
enum class StatusType {
    Strength,      // 力量
    Dexterity,     // 敏捷
    Vulnerable,    // 易伤
    Weak,          // 虚弱
    Metallicize,   // 金属化
    Barricade,     // 壁垒
    NoxiousFumes   // 毒雾
};

// 玩家出牌时的目标约束。所有显式目标都必须存活。
enum class TargetType {
    None,         // 不提交目标。
    Self,         // 不提交目标，引擎将出牌玩家作为目标传给内容回调。
    SingleEnemy,  // 一名敌人。
    SingleAlly,   // 另一名玩家。
    SingleUnit    // 任意一名玩家或敌人，允许选择自己。
};

}  // namespace battle
