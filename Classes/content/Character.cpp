#include "Character.h"
#include "Card.h"
#include "Relic.h"

namespace content {

// 按“打击、防御、专属特色牌”的固定顺序生成初始卡组 ID 列表（洗牌与发牌由战斗引擎处理）
std::vector<std::string> Character::startingDeck() const {
    std::vector<std::string> deck(strikes, kStrike);
    deck.insert(deck.end(), defends, kDefend);
    deck.insert(deck.end(), signatureCards.begin(), signatureCards.end());
    return deck;
}

// 创建并返回游戏内全部内置角色配置
std::vector<Character> createCharacters() {
    return {
        {kIronclad, "铁甲战士", "用痛击发动攻击，积累格挡后可用全身撞击追击。",
         80, 0, kBurningBlood, 5, 4, {kBash}},
        {kSilent, "静默猎手", "首回合额外抽牌，用中和攻击、生存者防御，可通过奖励获得中毒牌。",
         70, 0, kRingOfTheSnake, 5, 5, {kNeutralize, kSurvivor}}
    };
}

}  // namespace content
