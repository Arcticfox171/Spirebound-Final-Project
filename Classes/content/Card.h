#pragma once

#include "Effect.h"

#include <functional>
#include <string>
#include <vector>

namespace content {

// 跨文件共用的卡牌 ID（供初始卡组与规则配置引用）
inline constexpr char kStrike[] = "strike";          // 打击
inline constexpr char kDefend[] = "defend";          // 防御
inline constexpr char kBash[] = "bash";              // 痛击
inline constexpr char kNeutralize[] = "neutralize";  // 中和
inline constexpr char kSurvivor[] = "survivor";      // 生存者
inline constexpr char kBodySlam[] = "body_slam";     // 全身撞击
inline constexpr char kPoison[] = "deadly_poison";   // 致命毒药
inline constexpr char kPrepared[] = "prepared";      // 早有准备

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
        Skill,   // 技能牌
        Power    // 能力牌（生效后本场不再进入牌堆）
    };

    // 卡牌目标范围
    enum class Target {
        Self,       // 自身
        OneEnemy,   // 单个敌人
        AllEnemies  // 全体敌人
    };

    // 出牌效果结算函数：参数依次为出牌者格挡值、目标中毒层数，返回顺序即效果执行顺序
    using Rule = std::function<std::vector<Effect>(int block, int poison)>;

    std::string id;           // 卡牌 ID
    std::string name;         // 牌面显示名称
    std::string description;  // 牌面效果描述
    int cost;                 // 能量费用
    Kind kind;                // 卡牌类别
    Target target;            // 目标范围
    CardRarity rarity;        // 稀有度
    std::string characterId;  // 所属角色 ID（空字符串表示通用牌）
    Rule rule;                // 效果计算规则
    bool exhaust = false;     // 打出后是否消耗

    // 判断该牌能否作为指定角色的战后奖励（非基础牌且非升级牌，属于通用或该角色专属）
    bool canReward(const std::string& character_id) const;

    // 按卡面规则计算效果列表（block 与 poison 不可为负，不含通用状态加成）
    std::vector<Effect> play(int block, int poison) const;
};

// 创建并返回全部内置卡牌配置（upgraded 为 true 时返回升级版，ID 与名称以 "+" 结尾）
std::vector<CardSpec> createCards(bool upgraded = false);

}  // namespace content
