#include "Enemy.h"

#include <stdexcept>
#include <utility>

namespace content {
namespace {

// 防御类招式 ID（选目标轮换时不计入进攻轮次）
constexpr char kBrace[] = "brace";  // 精英怪格挡
constexpr char kGuard[] = "guard";  // 首领防御

}  // namespace

// 初始化敌人基础属性并校验 ID 非空、最大生命值为正
Enemy::Enemy(std::string id, std::string name, int max_hp, MonsterRank rank)
    : id_(std::move(id)), name_(std::move(name)), max_hp_(max_hp), rank_(rank) {
    if (id_.empty() || max_hp_ <= 0) {
        throw std::invalid_argument("Invalid enemy ID or health");
    }
}

// 根据非防御行动次数轮流选择下一个存活玩家，全员阵亡时返回空
std::optional<std::size_t> Enemy::nextPlayer(
    const std::vector<std::string>& history, const std::vector<bool>& alive) {
    // 统计已执行的进攻或施毒次数，防御招式不占用轮次
    std::size_t turns = 0;
    for (const auto& move : history) {
        if (move != kGuard && move != kBrace) {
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

// 构造普通怪（大颚虫、真菌兽），并校验攻击循环非空且伤害非负
NormalMonster::NormalMonster(std::string id, std::string name, int max_hp, std::vector<int> attacks)
    : Enemy(std::move(id), std::move(name), max_hp, MonsterRank::Normal),
      attacks_(std::move(attacks)) {
    if (attacks_.empty()) {
        throw std::invalid_argument("Empty attack cycle");
    }
    for (int damage : attacks_) {
        if (damage < 0) {
            throw std::invalid_argument("Negative attack damage");
        }
    }
}

// 按已行动次数取模，循环打出预设伤害
Enemy::Move NormalMonster::nextMove(int, const std::vector<std::string>& history) const {
    const auto index = history.size() % attacks_.size();
    return {"bite", {EffectKind::Damage, attacks_[index]}};
}

// 构造精英怪（地精大块头）
EliteMonster::EliteMonster() : Enemy("gremlin_nob", "地精大块头", 82, MonsterRank::Elite) {}

// 固定三回合循环：格挡（9）-> 重击（14）-> 普攻（8）
Enemy::Move EliteMonster::nextMove(int, const std::vector<std::string>& history) const {
    if (history.empty() || history.back() == "strike") {
        return {kBrace, {EffectKind::Block, 9}};
    }
    if (history.back() == kBrace) {
        return {"smash", {EffectKind::Damage, 14}};
    }
    return {"strike", {EffectKind::Damage, 8}};
}

// 构造首领（守护者）
BossMonster::BossMonster() : Enemy("guardian", "守护者", 120, MonsterRank::Boss) {}

Enemy::Move BossMonster::nextMove(int hp, const std::vector<std::string>& history) const {
    // 半血及以下立即切入狂暴阶段：先打狂暴重击（12），实际打出后下一招施毒（4）
    if (hp <= maxHp() / 2) {
        if (!history.empty() && history.back() == "enraged") {
            return {"toxic_mist", {EffectKind::Poison, 4}};
        }
        return {"enraged", {EffectKind::Damage, 12}};
    }

    // 半血以上交替行动：斩击（6）与防御（8）
    if (!history.empty() && history.back() == "slash") {
        return {kGuard, {EffectKind::Block, 8}};
    }
    return {"slash", {EffectKind::Damage, 6}};
}

// 创建并返回游戏内全部内置敌人配置
std::vector<std::shared_ptr<const Enemy>> createEnemies() {
    return {
        std::make_shared<NormalMonster>("jaw_worm", "大颚虫", 42, std::vector<int>{11, 7, 6}),
        std::make_shared<NormalMonster>("fungi_beast", "真菌兽", 36, std::vector<int>{5, 7, 9}),
        std::make_shared<EliteMonster>(),
        std::make_shared<BossMonster>()
    };
}

}  // namespace content
