#include "ui/battle/ContentBattleSession.h"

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

}  // namespace

ContentBattleSession::ContentBattleSession(std::shared_ptr<const content::GameplayData> data)
    : data_(data ? std::move(data) : std::make_shared<content::GameplayData>()) {}

std::optional<CardViewInfo> ContentBattleSession::findCardInfo(const battle::CardId& id) const {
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

    return std::nullopt;
}

std::optional<CharacterViewInfo> ContentBattleSession::findCharacterInfo(
    const battle::CharacterId& id) const {
    if (const auto* hero = data_->findCharacter(id)) {
        return CharacterViewInfo{hero->id, hero->name, hero->description};
    }
    return std::nullopt;
}

std::optional<EnemyViewInfo> ContentBattleSession::findEnemyInfo(const battle::EnemyId& id) const {
    if (const auto* enemy = data_->findEnemy(id)) {
        return EnemyViewInfo{enemy->id(), enemy->name()};
    }
    return std::nullopt;
}

std::optional<RelicViewInfo> ContentBattleSession::findRelicInfo(const battle::RelicId& id) const {
    if (const auto* relic = data_->findRelic(id)) {
        return RelicViewInfo{relic->id, relic->name, relic->description};
    }
    return std::nullopt;
}

std::optional<CardPreview> ContentBattleSession::previewCard(
    const battle::CardId& id,
    const battle::BattleState& state,
    std::optional<battle::EntityId> target_enemy_id) const {
    if (const auto* card = data_->findCard(id)) {
        return ui::previewCard(*card, state, getLocalPlayerId(), target_enemy_id);
    }
    return std::nullopt;
}

void ContentBattleSession::setUpdateListener(UpdateCallback callback) {
    update_listener_ = std::move(callback);
}

void ContentBattleSession::setFeedbackListener(FeedbackCallback callback) {
    feedback_listener_ = std::move(callback);
}

}  // namespace ui
