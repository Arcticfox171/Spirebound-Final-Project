#pragma once

namespace content {

// 战斗效果类型
enum class EffectKind {
    Damage,        // 造成伤害
    Block,         // 获得格挡
    Poison,        // 施加中毒层数
    RemovePoison,  // 移除中毒层数
    Draw,          // 抽取手牌
    Heal           // 恢复生命值
};

// 单条规则结算产生的效果：根据卡牌、遗物与敌人规则计算效果类型与原始数值
struct Effect {
    EffectKind kind;  // 效果类型
    int amount;       // 效果数值（非负，具体含义由 kind 决定）
};

}  // namespace content
