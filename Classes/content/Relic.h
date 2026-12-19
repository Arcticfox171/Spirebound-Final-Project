#pragma once

#include "Effect.h"

#include <optional>
#include <string>
#include <vector>

namespace content {

// 跨文件共用的初始遗物 ID（供角色配置引用）
inline constexpr char kGuardRivet[] = "guard_rivet";  // 护盾铆钉
inline constexpr char kSporeVial[] = "spore_vial";    // 孢子瓶

// 遗物的静态配置与触发规则定义
struct Relic {
    // 遗物触发时机
    enum class Trigger {
        BattleStart,  // 战斗开始时
        CardPlayed,   // 持有者打出卡牌时
        TurnEnd       // 持有者回合结束时
    };

    std::string id;                // 遗物 ID
    std::string name;              // 遗物显示名称
    std::string description;       // 遗物效果描述
    Trigger trigger;               // 触发时机
    Effect effect;                 // 触发后产生的效果
    std::string requiredCard;      // 指定触发卡牌 ID（仅 CardPlayed 类型使用）
    bool requiresNoBlock = false;  // 是否要求持有者当前无格挡（格挡为 0）

    // 判断事件是否触发遗物并返回效果（不满足条件返回空，调用方需先确认事件属于持有者）
    std::optional<Effect> onEvent(
        Trigger event, int block, const std::string& card_id = {}) const;
};

// 创建并返回全部内置遗物配置
std::vector<Relic> createRelics();

}  // namespace content
