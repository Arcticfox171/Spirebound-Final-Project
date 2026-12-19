#include "GameplayData.h"

#include <set>
#include <stdexcept>

namespace content {
namespace {

// 按 id 字段在列表中查找对象，未找到返回 nullptr
template <typename T>
const T* findById(const std::vector<T>& items, const std::string& id) {
    for (const auto& item : items) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

// 校验 ID 非空且在当前类别内不重复，否则抛出异常
void checkId(std::set<std::string>& ids, const std::string& id) {
    if (id.empty() || !ids.insert(id).second) {
        throw std::logic_error("Empty or duplicate content ID: " + id);
    }
}

}  // namespace

// 加载四类内置配置，并统一校验数值合法性与跨表 ID 引用
GameplayData::GameplayData()
    : characters_(createCharacters()), cards_(createCards()),
      enemies_(createEnemies()), relics_(createRelics()) {
    // 分别记录四类对象的 ID 集合（不同类别之间允许同名 ID）
    std::set<std::string> heroes, cards, enemies, relics;

    // 校验角色数值范围、初始遗物与初始卡组引用
    for (const auto& hero : characters_) {
        checkId(heroes, hero.id);
        if (hero.maxHp <= 0 || hero.blockRetainPercent < 0 || hero.blockRetainPercent > 100 ||
            hero.strikes < 0 || hero.defends < 0) {
            throw std::logic_error("Invalid character: " + hero.id);
        }
        if (!findRelic(hero.starterRelic)) {
            throw std::logic_error("Unknown starting relic: " + hero.starterRelic);
        }
        for (const auto& id : hero.startingDeck()) {
            const auto* card = findCard(id);
            if (!card || (!card->characterId.empty() && card->characterId != hero.id)) {
                throw std::logic_error("Invalid starting card: " + id);
            }
        }
    }

    // 校验卡牌规则、费用及所属角色
    for (const auto& card : cards_) {
        checkId(cards, card.id);
        const bool unknown_owner = !card.characterId.empty() && !heroes.count(card.characterId);
        if (!card.rule || card.cost < 0 || unknown_owner) {
            throw std::logic_error("Invalid card: " + card.id);
        }
    }

    // 校验敌人 ID 唯一性
    for (const auto& enemy : enemies_) {
        checkId(enemies, enemy->id());
    }

    // 校验遗物 ID 及出牌类遗物关联的卡牌
    for (const auto& relic : relics_) {
        checkId(relics, relic.id);
        if (relic.trigger == Relic::Trigger::CardPlayed && !cards.count(relic.requiredCard)) {
            throw std::logic_error("Unknown relic card: " + relic.requiredCard);
        }
    }
}

// 按 ID 查找各类配置，未找到返回 nullptr
const Character* GameplayData::findCharacter(const std::string& id) const {
    return findById(characters_, id);
}

const CardSpec* GameplayData::findCard(const std::string& id) const {
    return findById(cards_, id);
}

const Relic* GameplayData::findRelic(const std::string& id) const {
    return findById(relics_, id);
}

const Enemy* GameplayData::findEnemy(const std::string& id) const {
    for (const auto& enemy : enemies_) {
        if (enemy->id() == id) {
            return enemy.get();
        }
    }
    return nullptr;
}

// 筛选指定角色的候选奖励卡牌 ID（未知角色返回空列表，可选按稀有度过滤）
std::vector<std::string> GameplayData::rewardCards(
    const std::string& character_id, std::optional<CardRarity> rarity) const {
    std::vector<std::string> ids;
    if (!findCharacter(character_id)) {
        return ids;
    }
    for (const auto& card : cards_) {
        if (card.canReward(character_id) && (!rarity || *rarity == card.rarity)) {
            ids.push_back(card.id);
        }
    }
    return ids;
}

// 筛选可作为公共奖励的遗物 ID（排除已装备遗物及所有角色的初始遗物）
std::vector<std::string> GameplayData::availableRelics(
    const std::vector<std::string>& equipped) const {
    // 收集需排除的遗物：玩家已装备的遗物 + 所有角色的专属初始遗物
    std::set<std::string> excluded(equipped.begin(), equipped.end());
    for (const auto& hero : characters_) {
        excluded.insert(hero.starterRelic);
    }

    std::vector<std::string> ids;
    for (const auto& relic : relics_) {
        if (!excluded.count(relic.id)) {
            ids.push_back(relic.id);
        }
    }
    return ids;
}

// 筛选指定怪物等级的全部敌人 ID
std::vector<std::string> GameplayData::enemyIds(MonsterRank rank) const {
    std::vector<std::string> ids;
    for (const auto& enemy : enemies_) {
        if (enemy->rank() == rank) {
            ids.push_back(enemy->id());
        }
    }
    return ids;
}

}  // namespace content
