#pragma once

namespace content {

// 战斗效果类型
enum class EffectKind {
    Damage,        // 造成伤害
    Block,         // 获得格挡
    Poison,        // 施加中毒层数
    RemovePoison,  // 移除中毒层数
    Draw,          // 抽取手牌
    Heal,          // 恢复生命值
    Energy,        // 获得能量
    Discard,       // 弃置手牌
    Vulnerable,    // 施加易伤
    Weak,          // 施加虚弱
    Strength,      // 获得力量
    Dexterity,     // 获得敏捷
    Metallicize,   // 获得金属化（回合结束获得格挡）
    Barricade,     // 获得壁垒（回合开始保留全部格挡）
    NoxiousFumes   // 获得毒雾（每回合开始对全体敌人施毒）
};

// 单条规则结算产生的效果（仅描述基础效果与数值，状态维护与加成由战斗引擎结算）
struct Effect {
    EffectKind kind;  // 效果类型
    int amount;       // 效果数值（基础值、层数或持续回合数，不含通用状态加成）
};

}  // namespace content
