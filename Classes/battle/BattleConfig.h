#pragma once

#include "BattleTypes.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace battle {

struct BattleRules {
    int energyPerTurn = 3;  // 玩家回合开始时，将当前能量重置为该值。
    int cardsPerTurn = 5;   // 玩家回合开始时的基础抽牌量。
    int maxHandSize = 10;   // 手牌到达上限时停止抽牌，牌堆顶牌保留。
};

// 调用方提供的本场实际属性，可随冒险进度变化。
struct PlayerSetup {
    CharacterId characterId;
    int maxHp = 0;  // 本场最大生命值，必填且为正值。
    std::optional<int> initialHp = std::nullopt;  // 省略时为满血，显式值须在 [1, maxHp] 内。
    // 本场牌组，空列表表示零张牌。允许重复定义 ID，引擎逐张创建实例并洗牌。
    std::vector<CardId> deck;
    // 本场持有的遗物及触发顺序，空列表表示无遗物。同一玩家内的遗物 ID 须唯一。
    std::vector<RelicId> relics;
    // 自身回合开始时的格挡保留百分比，显式值须在 [0, 100] 内，省略时使用角色定义的默认值。
    std::optional<int> blockRetainPercent = std::nullopt;
};

struct EnemySetup {
    EnemyId enemyId;  // 可以配置多名使用同一定义的敌人。
    // 省略时为满血，显式值须在 [1, 定义的 maxHp] 内。
    std::optional<int> initialHp = std::nullopt;
};

struct BattleConfig {
    BattleRules rules;                 // 能量和抽牌量可为零，手牌上限须为正。
    std::vector<PlayerSetup> players;  // 1 或 2 名，顺序用于分配 ID 和结算回合。
    std::vector<EnemySetup> enemies;    // 至少 1 名，顺序用于分配 ID 和结算行动。
    std::uint32_t randomSeed = 0;       // 每场战斗使用该种子，0 也是固定种子。
};

}  // namespace battle
