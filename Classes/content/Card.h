#pragma once

#include "Effect.h"

#include <functional>
#include <string>
#include <vector>

namespace content {

// 跨文件共用的基础牌 ID（供初始卡组与遗物规则引用）
inline constexpr char kStrike[] = "strike";             // 打击
inline constexpr char kDefend[] = "defend";             // 防御
inline constexpr char kBodySlam[] = "body_slam";        // 全身撞击
inline constexpr char kPoison[] = "deadly_poison";      // 致命毒药
inline constexpr char kPoisonBurst[] = "poison_burst";  // 破毒刺

// 卡牌稀有度
enum class CardRarity {
    Basic,   // 基础牌（初始卡组自带，不进入奖励池）
    Common,  // 普通牌
    Rare     // 稀有牌
};

// 单张卡牌的静态配置与规则定义
struct CardSpec {
    // 卡牌类别
    enum class Kind {
        Attack,  // 攻击牌
        Skill    // 技能牌
    };

    // 卡牌目标
    enum class Target {
        Self,       // 自身
        OneEnemy,   // 单个敌人
        AllEnemies  // 全体敌人
    };

    // 出牌效果结算函数：参数依次为出牌者格挡值、目标中毒层数，返回顺序即效果执行顺序
    using Rule = std::function<std::vector<Effect>(int block, int poison)>;

    std::string id;           // 卡牌ID
    std::string name;         // 牌面显示名称
    std::string description;  // 牌面效果描述
    int cost;                 // 能量费用
    Kind kind;                // 卡牌类别
    Target target;            // 目标范围
    CardRarity rarity;        // 稀有度
    std::string characterId;  // 所属角色 ID（空字符串表示通用牌）
    Rule rule;                // 效果计算规则
    bool exhaust = false;     // 打出后是否消耗

    // 判断该牌能否作为指定角色的战后奖励（非基础牌，且为通用牌或该角色专属牌）
    bool canReward(const std::string& character_id) const;

    // 计算出牌产生的效果列表（block 与 poison 均不可为负）
    std::vector<Effect> play(int block, int poison) const;
};

// 创建并返回全部内置卡牌配置
std::vector<CardSpec> createCards();

}  // namespace content
