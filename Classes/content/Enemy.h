#pragma once

#include "Effect.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace content {

// 怪物等级
enum class MonsterRank {
    Normal,  // 普通怪
    Elite,   // 精英怪
    Boss     // 首领（Boss）
};

// 敌人基类：定义基础属性、行动决策接口与通用选目标逻辑
class Enemy {
public:
    // 单次敌人行动
    struct Move {
        std::string id;  // 行动 ID（用于记录历史和区分招式）
        Effect effect;   // 该行动产生的效果
    };

    virtual ~Enemy() = default;

    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    int maxHp() const { return max_hp_; }
    MonsterRank rank() const { return rank_; }

    // 根据当前血量与已执行行动历史推算下一步行动（预告不写入历史，可反复查询）
    virtual Move nextMove(
        int hp, const std::vector<std::string>& history) const = 0;

    // 按行动历史轮流选择存活玩家下标（防御行动不计入轮次，全员阵亡时返回空）
    static std::optional<std::size_t> nextPlayer(
        const std::vector<std::string>& history, const std::vector<bool>& alive);

protected:
    Enemy(std::string id, std::string name, int max_hp, MonsterRank rank);

private:
    std::string id_;    // 敌人 ID
    std::string name_;  // 敌人显示名称
    int max_hp_;        // 最大生命值（大于 0）
    MonsterRank rank_;  // 怪物等级
};

// 普通怪：按固定伤害序列循环攻击
class NormalMonster final : public Enemy {
public:
    NormalMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks);
    Move nextMove(int hp, const std::vector<std::string>& history) const override;

private:
    std::vector<int> attacks_;  // 循环使用的攻击伤害列表
};

// 精英怪（地精大块头）：按格挡、重击、普通攻击的顺序循环行动
class EliteMonster final : public Enemy {
public:
    EliteMonster();
    Move nextMove(int hp, const std::vector<std::string>& history) const override;
};

// 首领（守护者）：半血前交替斩击与防御，半血及以下转为狂暴重击与施毒
class BossMonster final : public Enemy {
public:
    BossMonster();
    Move nextMove(int hp, const std::vector<std::string>& history) const override;
};

// 创建并返回全部内置敌人配置
std::vector<std::shared_ptr<const Enemy>> createEnemies();

}  // namespace content
