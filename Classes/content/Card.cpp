#include "Card.h"
#include "Character.h"

#include <algorithm>
#include <stdexcept>

namespace content {
namespace {

using Kind = CardSpec::Kind;
using Target = CardSpec::Target;
using Effects = std::vector<Effect>;

// 将固定效果列表包装为规则函数
CardSpec::Rule fixed(const Effects& effects) {
    return [effects](int, int) { return effects; };
}

// 全身撞击：造成等同于当前格挡值的伤害
Effects bodySlam(int block, int) {
    return {{EffectKind::Damage, block}};
}

// 破毒刺：消耗至多 3 层中毒，先移除层数再造成基础 5 点加每层 4 点伤害
Effects poisonBurst(int, int poison) {
    const int spent = std::min(3, poison);
    return {{EffectKind::RemovePoison, spent}, {EffectKind::Damage, 5 + 4 * spent}};
}

// 巩固：再获得等量格挡，使当前格挡翻倍
Effects doubleBlock(int block, int) {
    return {{EffectKind::Block, block}};
}

// 灾祸：造成 4 点伤害，目标已中毒时再追加一段 6 点伤害
Effects bane(int, int poison) {
    Effects result = {{EffectKind::Damage, 4}};
    if (poison > 0) {
        result.push_back({EffectKind::Damage, 6});
    }
    return result;
}

// 催化剂：再施加等量中毒，使目标当前中毒层数翻倍
Effects catalyst(int, int poison) {
    return {{EffectKind::Poison, poison}};
}

}  // namespace

bool CardSpec::canReward(const std::string& character_id) const {
    return rarity != CardRarity::Basic && (characterId.empty() || characterId == character_id);
}

std::vector<Effect> CardSpec::play(int block, int poison) const {
    if (block < 0 || poison < 0) {
        throw std::invalid_argument("Negative block or poison");
    }
    return rule(block, poison);
}

// 创建并返回游戏内全部内置卡牌配置
std::vector<CardSpec> createCards() {
    return {
        // 基础牌（初始卡组自带，不进入奖励池）
        {kStrike, "打击", "造成6点伤害。", 1, Kind::Attack, Target::OneEnemy,
         CardRarity::Basic, "", fixed({{EffectKind::Damage, 6}})},
        {kDefend, "防御", "获得5点格挡。", 1, Kind::Skill, Target::Self,
         CardRarity::Basic, "", fixed({{EffectKind::Block, 5}})},
        {kBodySlam, "全身撞击", "造成等于自身格挡的伤害。", 1, Kind::Attack,
         Target::OneEnemy, CardRarity::Basic, kIronclad, bodySlam},
        {kPoison, "致命毒药", "施加5层中毒。", 1, Kind::Skill, Target::OneEnemy,
         CardRarity::Basic, kSilent, fixed({{EffectKind::Poison, 5}})},
        {kPoisonBurst, "破毒刺", "消耗至多3层中毒，造成5点伤害，每消耗1层再加4点。",
         1, Kind::Attack, Target::OneEnemy, CardRarity::Basic, kSilent, poisonBurst},

        // 铁甲战士专属牌
        {"iron_wave", "铁斩波", "获得5点格挡，造成5点伤害。", 1, Kind::Attack,
         Target::OneEnemy, CardRarity::Common, kIronclad,
         fixed({{EffectKind::Block, 5}, {EffectKind::Damage, 5}})},
        {"twin_strike", "双重打击", "造成两次5点伤害。", 1, Kind::Attack,
         Target::OneEnemy, CardRarity::Common, kIronclad,
         fixed({{EffectKind::Damage, 5}, {EffectKind::Damage, 5}})},
        {"entrench", "巩固", "使当前格挡翻倍。", 1, Kind::Skill, Target::Self,
         CardRarity::Rare, kIronclad, doubleBlock},
        {"heavy_shield", "重盾", "获得16点格挡。消耗。", 1, Kind::Skill, Target::Self,
         CardRarity::Rare, kIronclad, fixed({{EffectKind::Block, 16}}), true},

        // 静默猎手专属牌
        {"poisoned_stab", "带毒刺击", "造成6点伤害，施加3层中毒。", 1, Kind::Attack,
         Target::OneEnemy, CardRarity::Common, kSilent,
         fixed({{EffectKind::Damage, 6}, {EffectKind::Poison, 3}})},
        {"backflip", "后空翻", "获得5点格挡，抽2张牌。", 1, Kind::Skill, Target::Self,
         CardRarity::Common, kSilent, fixed({{EffectKind::Block, 5}, {EffectKind::Draw, 2}})},
        {"bane", "灾祸", "造成4点伤害，若目标已中毒，再造成6点伤害。", 1,
         Kind::Attack, Target::OneEnemy, CardRarity::Rare, kSilent, bane},
        {"catalyst", "催化剂", "使目标当前中毒层数翻倍。消耗。", 1,
         Kind::Skill, Target::OneEnemy, CardRarity::Rare, kSilent, catalyst, true},

        // 通用奖励牌
        {"dagger_spray", "匕首雨", "对所有存活敌人造成两轮4点伤害。", 1,
         Kind::Attack, Target::AllEnemies, CardRarity::Common, "",
         fixed({{EffectKind::Damage, 4}, {EffectKind::Damage, 4}})},
        {"insight", "洞见", "抽2张牌。消耗。", 0, Kind::Skill, Target::Self,
         CardRarity::Rare, "", fixed({{EffectKind::Draw, 2}}), true},
        {"bandage_up", "包扎", "回复6点生命。消耗。", 1, Kind::Skill, Target::Self,
         CardRarity::Common, "", fixed({{EffectKind::Heal, 6}}), true}
    };
}

}  // namespace content
