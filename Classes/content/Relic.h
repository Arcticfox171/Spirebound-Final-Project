#pragma once

#include "Effect.h"

#include <optional>
#include <string>
#include <vector>

namespace content {

struct CardSpec;

// 跨文件共用的遗物 ID（供角色初始遗物与规则配置引用）
inline constexpr char kBurningBlood[] = "burning_blood";        // 燃烧之血
inline constexpr char kRingOfTheSnake[] = "ring_of_the_snake";  // 蛇之戒指
inline constexpr char kOrichalcum[] = "orichalcum";             // 奥利哈钢

// 遗物的静态配置与触发规则定义（本身不保存运行期计数，多人同持时由各自出牌记录传入）
struct Relic {
    // 遗物触发时机
    enum class Trigger {
        BattleStart,  // 战斗开始时
        OpeningTurn,  // 首回合重置格挡与能量后、抽牌前
        CardPlayed,   // 持有者打出卡牌时
        TurnEnd,      // 持有者回合结束时
        Victory       // 战斗胜利时
    };

    std::string id;                // 遗物 ID
    std::string name;              // 遗物显示名称
    std::string description;       // 遗物效果描述
    Trigger trigger;               // 触发时机
    Effect effect;                 // 触发后产生的效果
    bool requiresNoBlock = false;  // 是否要求持有者当前无格挡（格挡为 0）

    // 判断事件是否触发遗物（出牌时传当前卡牌与本回合累计攻击牌数，其他事件传 nullptr 和 0，不触发返回空）
    std::optional<Effect> onEvent(Trigger event, int block, const CardSpec* card,
                                  int attacks_played) const;
};

// 创建并返回全部内置遗物配置（初始遗物归属由角色配置指定）
std::vector<Relic> createRelics();

}  // namespace content
