#include "Character.h"
#include "Card.h"
#include "Relic.h"

namespace content {

// 按“打击、防御、专属特色牌”的固定顺序生成初始卡组（洗牌与生成卡牌实例由战斗引擎处理）
std::vector<std::string> Character::startingDeck() const {
    std::vector<std::string> deck(strikes, kStrike);
    deck.insert(deck.end(), defends, kDefend);
    deck.insert(deck.end(), signatureCards.begin(), signatureCards.end());
    return deck;
}

// 创建并返回游戏内全部内置角色配置
std::vector<Character> createCharacters() {
    return {
        {kIronclad, "铁甲战士", "保留一半格挡，用全身撞击把格挡转化为伤害。",
         80, 50, kGuardRivet, 5, 4, {kBodySlam}},
        {kSilent, "静默猎手", "先施毒，再用破毒刺消耗中毒层数追加伤害。",
         70, 0, kSporeVial, 5, 5, {kPoison, kPoisonBurst}}
    };
}

}  // namespace content
