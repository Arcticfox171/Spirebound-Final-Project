#pragma once

#include "Effect.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace content {

// 怪物等级
enum class MonsterRank {
    Normal,  // 普通怪
    Elite,   // 精英怪
    Boss     // 首领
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

    // 单段伤害跨过阶段血量阈值时返回追加格挡值（默认无转阶段机制，返回 0）
    virtual int phaseBlock(int before_hp, int after_hp) const;

    // 从起始下标 first 起按有效攻击次数轮流选择存活玩家（蓄力与空闲不计轮次，全员阵亡返回空）
    static std::optional<std::size_t> nextPlayer(
        const std::vector<std::string>& history, const std::vector<bool>& alive,
        std::size_t first = 0);

protected:
    Enemy(std::string id, std::string name, int max_hp, MonsterRank rank, std::vector<int> attacks);

    // 按下标取模读取常规攻击循环中的伤害值
    int attackAt(std::size_t index) const;

private:
    std::string id_;            // 敌人 ID
    std::string name_;          // 敌人显示名称
    int max_hp_;                // 最大生命值（大于 0）
    MonsterRank rank_;          // 怪物等级
    std::vector<int> attacks_;  // 常规攻击伤害循环序列（非空且各项非负）
};

// 普通怪：按固定伤害序列循环攻击
class NormalMonster final : public Enemy {
public:
    NormalMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks);
    Move nextMove(int hp, const std::vector<std::string>& history) const override;
};

// 精英怪：按伤害序列循环行动（伤害为 0 时执行蓄力，其余回合直接攻击）
class EliteMonster final : public Enemy {
public:
    EliteMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks);
    Move nextMove(int hp, const std::vector<std::string>& history) const override;
};

// 首领（守护者）：半血前按常规序列斩击，首次降至半血获得格挡并转入第二阶段循环
class BossMonster final : public Enemy {
public:
    BossMonster();
    int phaseBlock(int before_hp, int after_hp) const override;
    Move nextMove(int hp, const std::vector<std::string>& history) const override;
};

// 创建并返回全部内置敌人配置
std::vector<std::shared_ptr<const Enemy>> createEnemies();

}  // namespace content
