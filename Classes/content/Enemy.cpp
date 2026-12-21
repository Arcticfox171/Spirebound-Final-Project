#include "Enemy.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace content {

// 初始化敌人基础属性，并校验 ID 非空、最大生命值为正及攻击序列合法
Enemy::Enemy(std::string id, std::string name, int max_hp, MonsterRank rank,
             std::vector<int> attacks)
    : id_(std::move(id)), name_(std::move(name)), max_hp_(max_hp), rank_(rank),
      attacks_(std::move(attacks)) {
    if (id_.empty() || max_hp_ <= 0 || attacks_.empty()) {
        throw std::invalid_argument("Invalid enemy definition");
    }
    for (int damage : attacks_) {
        if (damage < 0) {
            throw std::invalid_argument("Negative attack damage");
        }
    }
}

// 按下标取模循环读取常规攻击伤害
int Enemy::attackAt(std::size_t index) const {
    return attacks_[index % attacks_.size()];
}

// 默认无转阶段格挡，返回 0
int Enemy::phaseBlock(int, int) const {
    return 0;
}

// 从起始下标 first 起按有效攻击次数轮流选择存活玩家，全员阵亡返回空
std::optional<std::size_t> Enemy::nextPlayer(
    const std::vector<std::string>& history, const std::vector<bool>& alive, std::size_t first) {
    // 统计实际指向玩家的行动次数，蓄力与空闲不消耗轮次
    std::size_t turns = first;
    for (const auto& move : history) {
        if (move != "prepare" && move != "idle") {
            ++turns;
        }
    }

    // 从当前轮次对应下标起顺延查找首位存活玩家
    for (std::size_t offset = 0; offset < alive.size(); ++offset) {
        const auto index = (turns + offset) % alive.size();
        if (alive[index]) {
            return index;
        }
    }
    return std::nullopt;
}

// 构造普通怪
NormalMonster::NormalMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks)
    : Enemy(std::move(id), std::move(name), max_hp, MonsterRank::Normal, std::move(attacks)) {}

// 按已行动次数循环打出预设伤害
Enemy::Move NormalMonster::nextMove(int, const std::vector<std::string>& history) const {
    return {"bite", {EffectKind::Damage, attackAt(history.size())}};
}

// 构造精英怪
EliteMonster::EliteMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks)
    : Enemy(std::move(id), std::move(name), max_hp, MonsterRank::Elite, std::move(attacks)) {}

// 按序列循环行动：伤害为 0 时执行蓄力，其余回合直接攻击
Enemy::Move EliteMonster::nextMove(int, const std::vector<std::string>& history) const {
    const int damage = attackAt(history.size());
    if (damage == 0) {
        return {"prepare", {EffectKind::Damage, 0}};
    }
    return {"strike", {EffectKind::Damage, damage}};
}

// 构造首领（守护者）
BossMonster::BossMonster() : Enemy("guardian", "守护者", 120, MonsterRank::Boss, {6, 10, 14}) {}

// 单段伤害首次将血量打至半血及以下且未击杀时，追加 6 点格挡
int BossMonster::phaseBlock(int before_hp, int after_hp) const {
    return before_hp > maxHp() / 2 && after_hp > 0 && after_hp <= maxHp() / 2 ? 6 : 0;
}

Enemy::Move BossMonster::nextMove(int hp, const std::vector<std::string>& history) const {
    // 半血以上且尚未进入第二阶段时，按常规序列斩击（6 -> 10 -> 14）
    const auto first = std::find(history.begin(), history.end(), "enraged");
    if (hp > maxHp() / 2 && first == history.end()) {
        return {"slash", {EffectKind::Damage, attackAt(history.size())}};
    }

    // 进入第二阶段后按狂暴序列循环攻击（12 -> 8 -> 15），首招固定为 12
    constexpr int enraged[] = {12, 8, 15};
    const auto count = history.end() - first;
    return {"enraged", {EffectKind::Damage, enraged[count % 3]}};
}

// 创建并返回游戏内全部内置敌人配置
std::vector<std::shared_ptr<const Enemy>> createEnemies() {
    return {
        // 普通怪
        std::make_shared<NormalMonster>("jaw_worm", "大颚虫", 42, std::vector<int>{11, 7, 6}),
        std::make_shared<NormalMonster>("red_louse", "红虱虫", 15, std::vector<int>{4, 5}),
        std::make_shared<NormalMonster>("green_louse", "绿虱虫", 13, std::vector<int>{5, 3}),
        std::make_shared<NormalMonster>("fungi_beast", "真菌兽", 36, std::vector<int>{5, 7, 9}),
        std::make_shared<NormalMonster>("sneaky_gremlin", "卑鄙地精", 15, std::vector<int>{3, 4}),

        // 精英怪
        std::make_shared<EliteMonster>("gremlin_nob", "地精大块头", 82, std::vector<int>{0, 14, 6, 14}),
        std::make_shared<EliteMonster>("sentry", "哨卫", 56, std::vector<int>{6, 11, 7}),

        // 首领
        std::make_shared<BossMonster>()
    };
}

}  // namespace content
