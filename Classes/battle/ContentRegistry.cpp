#include "ContentRegistry.h"

#include <unordered_set>
#include <utility>

namespace battle {
namespace {

template <typename Definition>
std::optional<std::reference_wrapper<const Definition>> findDefinition(
    const std::unordered_map<std::string, Definition>& definitions, const std::string& id) {
    const auto it = definitions.find(id);
    if (it == definitions.end()) {
        return std::nullopt;
    }
    return std::cref(it->second);
}

}  // namespace

bool ContentRegistry::registerCard(CardDefinition definition) {
    if (definition.id.empty() || definition.cost < 0 || !definition.generateEffects ||
        (definition.type != CardType::Attack && definition.type != CardType::Skill &&
         definition.type != CardType::Power) ||
        (definition.type == CardType::Power && definition.exhaust)) {
        return false;
    }
    switch (definition.targetType) {
        case TargetType::None:
        case TargetType::Self:
        case TargetType::SingleEnemy:
        case TargetType::SingleAlly:
        case TargetType::SingleUnit:
            break;
        default:
            return false;
    }
    return cards.try_emplace(definition.id, std::move(definition)).second;
}

bool ContentRegistry::registerCharacter(CharacterDefinition definition) {
    if (definition.id.empty() || definition.maxHp <= 0 ||
        definition.blockRetainPercent < 0 || definition.blockRetainPercent > 100) {
        return false;
    }
    for (const auto& id : definition.startingDeck) {
        if (id.empty()) {
            return false;
        }
    }
    std::unordered_set<RelicId> seen;
    for (const auto& id : definition.startingRelics) {
        if (id.empty() || !seen.insert(id).second) {
            return false;
        }
    }
    return characters.try_emplace(definition.id, std::move(definition)).second;
}

bool ContentRegistry::registerEnemy(EnemyDefinition definition) {
    if (definition.id.empty() || definition.maxHp <= 0 ||
        !definition.generateIntent || !definition.generateEffects) {
        return false;
    }
    return enemies.try_emplace(definition.id, std::move(definition)).second;
}

bool ContentRegistry::registerRelic(RelicDefinition definition) {
    if (definition.id.empty() || definition.triggers.empty() || !definition.generateEffects) {
        return false;
    }
    std::unordered_set<RelicTrigger> seen;
    for (const auto trigger : definition.triggers) {
        if ((trigger != RelicTrigger::BattleStarted && trigger != RelicTrigger::CardPlayed &&
             trigger != RelicTrigger::TurnEnded && trigger != RelicTrigger::OpeningTurn &&
             trigger != RelicTrigger::Victory) || !seen.insert(trigger).second) {
            return false;
        }
    }
    return relics.try_emplace(definition.id, std::move(definition)).second;
}

std::optional<std::reference_wrapper<const CardDefinition>>
ContentRegistry::findCard(const CardId& id) const {
    return findDefinition(cards, id);
}

std::optional<std::reference_wrapper<const CharacterDefinition>>
ContentRegistry::findCharacter(const CharacterId& id) const {
    return findDefinition(characters, id);
}

std::optional<std::reference_wrapper<const EnemyDefinition>>
ContentRegistry::findEnemy(const EnemyId& id) const {
    return findDefinition(enemies, id);
}

std::optional<std::reference_wrapper<const RelicDefinition>>
ContentRegistry::findRelic(const RelicId& id) const {
    return findDefinition(relics, id);
}

}  // namespace battle
