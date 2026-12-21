#pragma once

#include <string>
#include <vector>

namespace content {

// 跨文件共用的角色 ID（供卡牌归属与角色配置引用）
inline constexpr char kIronclad[] = "ironclad";  // 铁甲战士
inline constexpr char kSilent[] = "silent";      // 静默猎手

// 角色静态模板（多名玩家可选同一角色，各自持有独立卡组）
struct Character {
    std::string id;                           // 角色 ID
    std::string name;                         // 角色显示名称
    std::string description;                  // 角色简介
    int maxHp;                                // 初始最大生命值（大于 0）
    int blockRetainPercent;                   // 回合开始保留格挡的百分比（0~100）
    std::string starterRelic;                 // 初始遗物 ID
    int strikes;                              // 初始卡组中“打击”的数量
    int defends;                              // 初始卡组中“防御”的数量
    std::vector<std::string> signatureCards;  // 初始卡组中的专属特色牌 ID 列表

    // 按固定顺序（打击、防御、专属特色牌）生成该角色的初始卡组 ID 列表
    std::vector<std::string> startingDeck() const;
};

// 创建并返回全部内置角色配置
std::vector<Character> createCharacters();

}  // namespace content
