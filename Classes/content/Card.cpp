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

// 巩固：再获得等同于当前格挡值的格挡，使格挡翻倍（不预加敏捷）
Effects entrench(int block, int) {
    return {{EffectKind::Block, block}};
}

// 灾祸：造成 damage 点伤害，目标已中毒时再追加一段等量伤害
CardSpec::Rule bane(int damage) {
    return [damage](int, int poison) {
        Effects result = {{EffectKind::Damage, damage}};
        if (poison > 0) {
            result.push_back({EffectKind::Damage, damage});
        }
        return result;
    };
}

// 催化剂：将目标当前中毒层数乘以 factor 倍（仅返回新增层数，上限 1000000）
CardSpec::Rule catalyst(int factor) {
    return [factor](int, int poison) {
        constexpr int limit = 1000000;
        const int current = std::min(poison, limit);
        return Effects{{EffectKind::Poison, std::min(limit, current * factor) - current}};
    };
}

}  // namespace

// 判断当前卡牌能否作为指定角色的战后奖励（非基础牌且非升级牌，属于通用牌或该角色专属牌）
bool CardSpec::canReward(const std::string& character_id) const {
    return !id.empty() && id.back() != '+' && rarity != CardRarity::Basic &&
           (characterId.empty() || characterId == character_id);
}

// 校验参数非负后调用卡牌规则函数，返回本次出牌产生的效果列表
std::vector<Effect> CardSpec::play(int block, int poison) const {
    if (block < 0 || poison < 0) {
        throw std::invalid_argument("Negative card input");
    }
    return rule(block, poison);
}

// 创建并返回全部内置卡牌配置（value 左为普通版、右为升级版，升级版统一追加 "+" 后缀）
std::vector<CardSpec> createCards(bool upgraded) {
    const auto value = [upgraded](auto base, auto plus) { return upgraded ? plus : base; };
    const int wave = value(5, 7);
    const int twin = value(5, 7);
    const int spray = value(4, 6);
    const int prepared = value(1, 2);
    const int whirlwind = value(3, 4);
    std::vector<CardSpec> cards = {
        // 基础牌（初始卡组自带，不进入奖励池）
        {kStrike, "打击", value("造成6点伤害。", "造成9点伤害。"), 1, Kind::Attack,
         Target::OneEnemy, CardRarity::Basic, "", fixed({{EffectKind::Damage, value(6, 9)}})},
        {kDefend, "防御", value("获得5点格挡。", "获得8点格挡。"), 1, Kind::Skill,
         Target::Self, CardRarity::Basic, "", fixed({{EffectKind::Block, value(5, 8)}})},
        {kBash, "痛击", value("造成8点伤害，施加2层易伤。", "造成10点伤害，施加3层易伤。"),
         2, Kind::Attack, Target::OneEnemy, CardRarity::Basic, kIronclad,
         fixed({{EffectKind::Damage, value(8, 10)}, {EffectKind::Vulnerable, value(2, 3)}})},
        {kNeutralize, "中和", value("造成3点伤害，施加1层虚弱。", "造成4点伤害，施加2层虚弱。"),
         0, Kind::Attack, Target::OneEnemy, CardRarity::Basic, kSilent,
         fixed({{EffectKind::Damage, value(3, 4)}, {EffectKind::Weak, value(1, 2)}})},
        {kSurvivor, "生存者", value("获得8点格挡，随机弃1张牌。", "获得11点格挡，随机弃1张牌。"),
         1, Kind::Skill, Target::Self, CardRarity::Basic, kSilent,
         fixed({{EffectKind::Block, value(8, 11)}, {EffectKind::Discard, 1}})},

        // 铁甲战士专属牌
        {"metallicize", "金属化", value("回合结束获得3点格挡。", "回合结束获得4点格挡。"),
         1, Kind::Power, Target::Self, CardRarity::Rare, kIronclad,
         fixed({{EffectKind::Metallicize, value(3, 4)}})},
        {"inflame", "燃烧", value("本场获得2点力量。", "本场获得3点力量。"),
         1, Kind::Power, Target::Self, CardRarity::Common, kIronclad,
         fixed({{EffectKind::Strength, value(2, 3)}})},
        {kBodySlam, "全身撞击", "造成等于自身格挡的伤害。", value(1, 0), Kind::Attack,
         Target::OneEnemy, CardRarity::Common, kIronclad, bodySlam},
        {"barricade", "壁垒", "本场回合开始时保留全部格挡。", value(3, 2), Kind::Power,
         Target::Self, CardRarity::Rare, kIronclad, fixed({{EffectKind::Barricade, 1}})},
        {"iron_wave", "铁斩波", value("获得5点格挡，造成5点伤害。", "获得7点格挡，造成7点伤害。"),
         1, Kind::Attack, Target::OneEnemy, CardRarity::Common, kIronclad,
         fixed({{EffectKind::Block, wave}, {EffectKind::Damage, wave}})},
        {"twin_strike", "双重打击", value("造成两次5点伤害。", "造成两次7点伤害。"),
         1, Kind::Attack, Target::OneEnemy, CardRarity::Common, kIronclad,
         fixed({{EffectKind::Damage, twin}, {EffectKind::Damage, twin}})},
        {"entrench", "巩固", "使当前格挡翻倍。", value(2, 1), Kind::Skill,
         Target::Self, CardRarity::Common, kIronclad, entrench},
        {"wish", "许愿", value("获得2层金属化和1点力量。", "获得3层金属化和1点力量。"),
         1, Kind::Power, Target::Self, CardRarity::Rare, kIronclad,
         fixed({{EffectKind::Metallicize, value(2, 3)}, {EffectKind::Strength, 1}})},

        // 静默猎手专属牌
        {"noxious_fumes", "毒雾", value("每回合开始对全体敌人施加2层中毒。",
                                    "每回合开始对全体敌人施加3层中毒。"),
         1, Kind::Power, Target::Self, CardRarity::Rare, kSilent,
         fixed({{EffectKind::NoxiousFumes, value(2, 3)}})},
        {"catalyst", "催化剂", value("使中毒层数翻倍。消耗。", "使中毒层数变为3倍。消耗。"),
         1, Kind::Skill, Target::OneEnemy, CardRarity::Rare, kSilent,
         catalyst(value(2, 3)), true},
        {kPoison, "致命毒药", value("施加5层中毒。", "施加7层中毒。"), 1, Kind::Skill,
         Target::OneEnemy, CardRarity::Common, kSilent, fixed({{EffectKind::Poison, value(5, 7)}})},
        {"footwork", "灵动步法", value("本场获得2点敏捷。", "本场获得3点敏捷。"),
         1, Kind::Power, Target::Self, CardRarity::Common, kSilent,
         fixed({{EffectKind::Dexterity, value(2, 3)}})},
        {"poisoned_stab", "带毒刺击", value("造成6点伤害，施加3层中毒。", "造成8点伤害，施加4层中毒。"),
         1, Kind::Attack, Target::OneEnemy, CardRarity::Common, kSilent,
         fixed({{EffectKind::Damage, value(6, 8)}, {EffectKind::Poison, value(3, 4)}})},
        {"backflip", "后空翻", value("获得5点格挡，抽2张牌。", "获得8点格挡，抽2张牌。"),
         1, Kind::Skill, Target::Self, CardRarity::Common, kSilent,
         fixed({{EffectKind::Block, value(5, 8)}, {EffectKind::Draw, 2}})},
        {"bane", "灾祸", value("造成7点伤害，目标中毒时追加7点。", "造成10点伤害，目标中毒时追加10点。"),
         1, Kind::Attack, Target::OneEnemy, CardRarity::Common, kSilent,
         bane(value(7, 10))},
        {"crippling_cloud", "致残毒云",
         value("对所有敌人施加4层中毒和2层虚弱。消耗。", "对所有敌人施加7层中毒和2层虚弱。消耗。"),
         2, Kind::Skill, Target::AllEnemies, CardRarity::Rare, kSilent,
         fixed({{EffectKind::Poison, value(4, 7)}, {EffectKind::Weak, 2}}), true},
        {"dagger_spray", "匕首雨", value("对所有敌人造成两次4点伤害。", "对所有敌人造成两次6点伤害。"),
         1, Kind::Attack, Target::AllEnemies, CardRarity::Common, kSilent,
         fixed({{EffectKind::Damage, spray}, {EffectKind::Damage, spray}})},

        // 通用奖励牌
        {kPrepared, "早有准备", value("抽1张牌，再随机弃1张牌。", "抽2张牌，再随机弃2张牌。"),
         0, Kind::Skill, Target::Self, CardRarity::Common, "",
         fixed({{EffectKind::Draw, prepared}, {EffectKind::Discard, prepared}})},
        {"insight", "洞见", value("抽2张牌。消耗。", "抽3张牌。消耗。"), 0, Kind::Skill,
         Target::Self, CardRarity::Rare, "", fixed({{EffectKind::Draw, value(2, 3)}}), true},
        {"whirlwind", "旋风斩", value("对所有敌人造成三次3点伤害。", "对所有敌人造成三次4点伤害。"),
         1, Kind::Attack, Target::AllEnemies, CardRarity::Rare, "",
         fixed({{EffectKind::Damage, whirlwind}, {EffectKind::Damage, whirlwind},
                {EffectKind::Damage, whirlwind}})}
    };
    if (upgraded) {
        for (auto& card : cards) {
            card.id += '+';
            card.name += '+';
        }
    }
    return cards;
}

}  // namespace content
