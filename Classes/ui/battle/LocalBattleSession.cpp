#include "ui/battle/LocalBattleSession.h"

#include "content/ContentRegistration.h"

#include <utility>

namespace ui {

namespace {

battle::TargetType toBattleTargetType(content::CardSpec::Target target) {
    switch (target) {
        case content::CardSpec::Target::Self:
            return battle::TargetType::Self;
        case content::CardSpec::Target::OneEnemy:
            return battle::TargetType::SingleEnemy;
        case content::CardSpec::Target::AllEnemies:
            return battle::TargetType::None;
    }
    return battle::TargetType::None;
}

battle::CardType toBattleCardType(content::CardSpec::Kind kind) {
    switch (kind) {
        case content::CardSpec::Kind::Attack:
            return battle::CardType::Attack;
        case content::CardSpec::Kind::Skill:
            return battle::CardType::Skill;
        case content::CardSpec::Kind::Power:
            return battle::CardType::Power;
    }
    return battle::CardType::Skill;
}

std::shared_ptr<const content::GameplayData> ensureGameplayData(
    std::shared_ptr<const content::GameplayData> data) {
    return data ? std::move(data) : std::make_shared<content::GameplayData>();
}

}  // namespace

LocalBattleSession::LocalBattleSession(std::shared_ptr<const content::GameplayData> data,
                                       const battle::BattleConfig& config,
                                       battle::EntityId local_player_id,
                                       bool multiplayer)
    : data_(ensureGameplayData(std::move(data))),
      engine_(content::makeContentRegistry(data_)),
      local_player_id_(local_player_id),
      multiplayer_(multiplayer) {
    const auto start_result = engine_.startBattle(config);
    startup_status_ = start_result.status;
}

std::optional<CardViewInfo> LocalBattleSession::findCardInfo(const battle::CardId& id) const {
    if (data_) {
        if (const auto* card = data_->findCard(id)) {
            CardViewInfo info;
            info.id = card->id;
            info.name = card->name;
            info.description = card->description;
            info.ownerCharacterId = card->characterId;
            info.cost = card->cost;
            info.type = toBattleCardType(card->kind);
            info.targetType = toBattleTargetType(card->target);
            info.isRare = (card->rarity == content::CardRarity::Rare);
            info.exhaust = card->exhaust;
            info.targetsAllEnemies = (card->target == content::CardSpec::Target::AllEnemies);
            return info;
        }
    }

    if (const auto def = engine_.getContent().findCard(id)) {
        const auto& card = def->get();
        CardViewInfo info;
        info.id = card.id;
        info.name = card.name;
        info.description = card.description;
        info.cost = card.cost;
        info.type = card.type;
        info.targetType = card.targetType;
        info.exhaust = card.exhaust;
        return info;
    }
    return std::nullopt;
}

std::optional<CharacterViewInfo> LocalBattleSession::findCharacterInfo(
    const battle::CharacterId& id) const {
    if (data_) {
        if (const auto* hero = data_->findCharacter(id)) {
            return CharacterViewInfo{hero->id, hero->name, hero->description};
        }
    }
    if (const auto def = engine_.getContent().findCharacter(id)) {
        const auto& hero = def->get();
        return CharacterViewInfo{hero.id, hero.name, hero.description};
    }
    return std::nullopt;
}

std::optional<EnemyViewInfo> LocalBattleSession::findEnemyInfo(const battle::EnemyId& id) const {
    if (data_) {
        if (const auto* enemy = data_->findEnemy(id)) {
            return EnemyViewInfo{enemy->id(), enemy->name()};
        }
    }
    if (const auto def = engine_.getContent().findEnemy(id)) {
        const auto& enemy = def->get();
        return EnemyViewInfo{enemy.id, enemy.name};
    }
    return std::nullopt;
}

std::optional<RelicViewInfo> LocalBattleSession::findRelicInfo(const battle::RelicId& id) const {
    if (data_) {
        if (const auto* relic = data_->findRelic(id)) {
            return RelicViewInfo{relic->id, relic->name, relic->description};
        }
    }
    if (const auto def = engine_.getContent().findRelic(id)) {
        const auto& relic = def->get();
        return RelicViewInfo{relic.id, relic.name, relic.description};
    }
    return std::nullopt;
}

battle::ValidationResult LocalBattleSession::submitCommand(const battle::BattleCommand& command) {
    const auto result = engine_.execute(command);
    if (!result.status.succeeded()) {
        if (feedback_listener_) {
            feedback_listener_(result.status);
        }
        return result.status;
    }

    if (update_listener_) {
        update_listener_(engine_.getState(), result.events);
    }
    return result.status;
}

void LocalBattleSession::setUpdateListener(UpdateCallback callback) {
    update_listener_ = std::move(callback);
}

void LocalBattleSession::setFeedbackListener(FeedbackCallback callback) {
    feedback_listener_ = std::move(callback);
}

}  // namespace ui
