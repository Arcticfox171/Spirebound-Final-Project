#pragma once

#include "Card.h"
#include "Character.h"
#include "Enemy.h"
#include "Relic.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace content {

// 游戏静态内容总表：统一持有角色、卡牌、敌人与遗物定义
class GameplayData {
public:
    // 加载全部内置内容，并校验 ID 唯一性、数值合法性与配置间 ID 引用
    GameplayData();

    // 获取各类内容的只读列表
    const std::vector<Character>& characters() const { return characters_; }
    const std::vector<CardSpec>& cards() const { return cards_; }
    const std::vector<std::shared_ptr<const Enemy>>& enemies() const { return enemies_; }
    const std::vector<Relic>& relics() const { return relics_; }

    // 按 ID 查找对应配置，未找到返回 nullptr（卡牌支持带 "+" 后缀查询升级版，如 "strike+"）
    const Character* findCharacter(const std::string& id) const;
    const CardSpec* findCard(const std::string& id) const;
    const Enemy* findEnemy(const std::string& id) const;
    const Relic* findRelic(const std::string& id) const;

    // 返回指定角色的候选奖励卡牌 ID（按配置顺序排列，可选按稀有度筛选；随机抽取由外层流程控制）
    std::vector<std::string> rewardCards(
        const std::string& character_id, std::optional<CardRarity> rarity = std::nullopt) const;

    // 返回可作为公共奖励的遗物 ID（排除所有角色初始遗物及玩家已装备遗物）
    std::vector<std::string> availableRelics(
        const std::vector<std::string>& equipped) const;

    // 返回指定怪物等级的全部敌人 ID
    std::vector<std::string> enemyIds(MonsterRank rank) const;

private:
    std::vector<Character> characters_;                  // 全部角色配置
    std::vector<CardSpec> cards_;                        // 全部普通版卡牌配置
    std::vector<std::shared_ptr<const Enemy>> enemies_;  // 全部敌人配置
    std::vector<Relic> relics_;                          // 全部遗物配置
    std::vector<CardSpec> upgradedCards_;                // 全部升级版卡牌配置（单独保存，不进入奖励池）
};

}  // namespace content
