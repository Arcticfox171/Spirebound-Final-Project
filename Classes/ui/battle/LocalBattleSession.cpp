#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ui {

namespace {

battle::ValidationResult makeOk() {
    return battle::ValidationResult{battle::BattleError::None, ""};
}

battle::ValidationResult makeError(battle::BattleError error, std::string message) {
    return battle::ValidationResult{error, std::move(message)};
}

bool intentsEqual(const std::optional<battle::EnemyIntent>& lhs,
                  const std::optional<battle::EnemyIntent>& rhs) {
    if (lhs.has_value() != rhs.has_value()) {
        return false;
    }
    if (!lhs.has_value()) {
        return true;
    }
    return lhs->actionId == rhs->actionId && lhs->type == rhs->type &&
           lhs->targetIds == rhs->targetIds && lhs->amount == rhs->amount;
}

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
    return kind == content::CardSpec::Kind::Attack ? battle::CardType::Attack
                                                   : battle::CardType::Skill;
}

battle::EnemyIntentType toIntentType(content::EffectKind kind) {
    switch (kind) {
        case content::EffectKind::Damage:
            return battle::EnemyIntentType::Attack;
        case content::EffectKind::Block:
            return battle::EnemyIntentType::Defend;
        case content::EffectKind::Poison:
            return battle::EnemyIntentType::ApplyPoison;
        default:
            return battle::EnemyIntentType::Other;
    }
}

}  // namespace

LocalBattleSession::LocalBattleSession(std::shared_ptr<const content::GameplayData> data,
                                       const battle::BattleConfig& config,
                                       battle::EntityId local_player_id,
                                       bool multiplayer)
    : data_(std::move(data)),
      rng_(config.randomSeed),
      local_player_id_(local_player_id),
      multiplayer_(multiplayer) {
    startBattle(config);
}

std::optional<CardViewInfo> LocalBattleSession::findCardInfo(const battle::CardId& id) const {
    if (!data_) {
        return std::nullopt;
    }
    const auto* card = data_->findCard(id);
    if (card == nullptr) {
        return std::nullopt;
    }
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

std::optional<CharacterViewInfo> LocalBattleSession::findCharacterInfo(
    const battle::CharacterId& id) const {
    if (!data_) {
        return std::nullopt;
    }
    const auto* hero = data_->findCharacter(id);
    if (hero == nullptr) {
        return std::nullopt;
    }
    return CharacterViewInfo{hero->id, hero->name, hero->description};
}

std::optional<EnemyViewInfo> LocalBattleSession::findEnemyInfo(const battle::EnemyId& id) const {
    if (!data_) {
        return std::nullopt;
    }
    const auto* enemy = data_->findEnemy(id);
    if (enemy == nullptr) {
        return std::nullopt;
    }
    return EnemyViewInfo{enemy->id(), enemy->name()};
}

std::optional<RelicViewInfo> LocalBattleSession::findRelicInfo(const battle::RelicId& id) const {
    if (!data_) {
        return std::nullopt;
    }
    const auto* relic = data_->findRelic(id);
    if (relic == nullptr) {
        return std::nullopt;
    }
    return RelicViewInfo{relic->id, relic->name, relic->description};
}

void LocalBattleSession::setUpdateListener(UpdateCallback callback) {
    update_listener_ = std::move(callback);
}

void LocalBattleSession::setFeedbackListener(FeedbackCallback callback) {
    feedback_listener_ = std::move(callback);
}

battle::PlayerState* LocalBattleSession::findPlayer(battle::EntityId id) {
    for (auto& player : state_.players) {
        if (player.unit.id == id) {
            return &player;
        }
    }
    return nullptr;
}

const battle::PlayerState* LocalBattleSession::findPlayer(battle::EntityId id) const {
    for (const auto& player : state_.players) {
        if (player.unit.id == id) {
            return &player;
        }
    }
    return nullptr;
}

battle::EnemyState* LocalBattleSession::findEnemy(battle::EntityId id) {
    for (auto& enemy : state_.enemies) {
        if (enemy.unit.id == id) {
            return &enemy;
        }
    }
    return nullptr;
}

const battle::EnemyState* LocalBattleSession::findEnemy(battle::EntityId id) const {
    for (const auto& enemy : state_.enemies) {
        if (enemy.unit.id == id) {
            return &enemy;
        }
    }
    return nullptr;
}

battle::UnitState* LocalBattleSession::findUnit(battle::EntityId id) {
    if (auto* player = findPlayer(id)) {
        return &player->unit;
    }
    if (auto* enemy = findEnemy(id)) {
        return &enemy->unit;
    }
    return nullptr;
}

const battle::UnitState* LocalBattleSession::findUnit(battle::EntityId id) const {
    if (const auto* player = findPlayer(id)) {
        return &player->unit;
    }
    if (const auto* enemy = findEnemy(id)) {
        return &enemy->unit;
    }
    return nullptr;
}

std::uint64_t LocalBattleSession::appendEvent(
    battle::BattleEventData data,
    std::optional<battle::EntityId> source_id,
    std::optional<battle::CardInstanceId> source_card,
    std::optional<battle::RelicId> source_relic) {
    battle::BattleEvent event;
    event.sequence = next_sequence_++;
    event.revision = state_.revision;
    event.round = state_.round;
    event.sourceId = source_id;
    event.sourceCardInstanceId = source_card;
    event.sourceRelicId = std::move(source_relic);
    event.data = std::move(data);
    log_.push_back(event);
    pending_batch_.push_back(std::move(event));
    return next_sequence_ - 1;
}

void LocalBattleSession::shuffleDrawPile(battle::PlayerState& player) {
    std::shuffle(player.drawPile.begin(), player.drawPile.end(), rng_);
    appendEvent(battle::DeckShuffled{
        player.unit.id, static_cast<std::uint64_t>(player.drawPile.size())});
}

void LocalBattleSession::drawCards(battle::PlayerState& player, int count,
                                   std::optional<battle::EntityId> source_id,
                                   std::optional<battle::CardInstanceId> source_card,
                                   std::optional<battle::RelicId> source_relic) {
    if (count <= 0 || player.unit.hp <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        if (static_cast<int>(player.hand.size()) >= state_.rules.maxHandSize) {
            break;
        }
        if (player.drawPile.empty()) {
            if (player.discardPile.empty()) {
                break;
            }
            player.drawPile = std::move(player.discardPile);
            player.discardPile.clear();
            shuffleDrawPile(player);
        }
        if (player.drawPile.empty()) {
            break;
        }
        battle::CardInstance drawn = player.drawPile.back();
        player.drawPile.pop_back();
        player.hand.push_back(drawn);
        appendEvent(battle::CardDrawn{player.unit.id, drawn}, source_id, source_card,
                    source_relic);
    }
}

void LocalBattleSession::applyDamage(battle::UnitState& target, int amount,
                                     std::optional<battle::EntityId> source_id,
                                     std::optional<battle::CardInstanceId> source_card,
                                     std::optional<battle::RelicId> source_relic) {
    if (amount <= 0 || target.hp <= 0) {
        return;
    }

    const int absorbed = std::min(target.block, amount);
    target.block -= absorbed;
    const int remaining = amount - absorbed;
    const int hp_lost = std::min(target.hp, remaining);
    target.hp -= hp_lost;

    appendEvent(battle::DamageDealt{target.id, amount, absorbed, hp_lost}, source_id,
                source_card, source_relic);

    if (target.hp == 0) {
        appendEvent(battle::UnitDied{target.id}, source_id, source_card, source_relic);
        if (auto* enemy = findEnemy(target.id)) {
            if (enemy->intent.has_value()) {
                enemy->intent = std::nullopt;
                appendEvent(battle::EnemyIntentChanged{enemy->unit.id, std::nullopt});
            }
        }
    }
}

void LocalBattleSession::applyBlock(battle::UnitState& target, int amount,
                                    std::optional<battle::EntityId> source_id,
                                    std::optional<battle::CardInstanceId> source_card,
                                    std::optional<battle::RelicId> source_relic) {
    if (amount <= 0 || target.hp <= 0) {
        return;
    }
    target.block += amount;
    appendEvent(battle::BlockGained{target.id, amount}, source_id, source_card, source_relic);
}

void LocalBattleSession::applyPoison(battle::UnitState& target, int stacks,
                                     std::optional<battle::EntityId> source_id,
                                     std::optional<battle::CardInstanceId> source_card,
                                     std::optional<battle::RelicId> source_relic) {
    if (stacks <= 0 || target.hp <= 0) {
        return;
    }
    const int previous = target.poison;
    target.poison += stacks;
    appendEvent(battle::PoisonChanged{target.id, previous, target.poison}, source_id,
                source_card, source_relic);
}

void LocalBattleSession::removePoison(battle::UnitState& target, int stacks,
                                      std::optional<battle::EntityId> source_id,
                                      std::optional<battle::CardInstanceId> source_card,
                                      std::optional<battle::RelicId> source_relic) {
    if (stacks <= 0 || target.hp <= 0 || target.poison <= 0) {
        return;
    }
    const int previous = target.poison;
    const int removed = std::min(target.poison, stacks);
    target.poison -= removed;
    appendEvent(battle::PoisonChanged{target.id, previous, target.poison}, source_id,
                source_card, source_relic);
}

void LocalBattleSession::applyHeal(battle::UnitState& target, int amount,
                                   std::optional<battle::EntityId> source_id,
                                   std::optional<battle::CardInstanceId> source_card,
                                   std::optional<battle::RelicId> source_relic) {
    if (amount <= 0 || target.hp <= 0) {
        return;
    }
    const int healed = std::min(amount, target.maxHp - target.hp);
    if (healed <= 0) {
        return;
    }
    target.hp += healed;
    appendEvent(battle::HpHealed{target.id, healed}, source_id, source_card, source_relic);
}

void LocalBattleSession::applyTurnStartStatus(battle::UnitState& unit) {
    if (unit.hp <= 0) {
        return;
    }

    if (unit.block > 0) {
        const std::int64_t retained =
            (static_cast<std::int64_t>(unit.block) * unit.blockRetainPercent) / 100;
        const int new_block = static_cast<int>(retained);
        const int lost = unit.block - new_block;
        if (lost > 0) {
            unit.block = new_block;
            appendEvent(battle::BlockLost{unit.id, lost});
        }
    }

    if (unit.poison > 0) {
        const int damage = unit.poison;
        const int hp_lost = std::min(unit.hp, damage);
        unit.hp -= hp_lost;
        if (hp_lost > 0) {
            appendEvent(battle::HpLost{unit.id, hp_lost, battle::HpLossCause::Poison});
        }
        const int previous = unit.poison;
        unit.poison = std::max(0, unit.poison - 1);
        appendEvent(battle::PoisonChanged{unit.id, previous, unit.poison});
        if (unit.hp == 0) {
            appendEvent(battle::UnitDied{unit.id});
            if (auto* enemy = findEnemy(unit.id)) {
                if (enemy->intent.has_value()) {
                    enemy->intent = std::nullopt;
                    appendEvent(battle::EnemyIntentChanged{enemy->unit.id, std::nullopt});
                }
            }
        }
    }
}

void LocalBattleSession::runPlayerTurnStart(battle::PlayerState& player) {
    if (player.unit.hp <= 0) {
        return;
    }
    appendEvent(battle::TurnStarted{player.unit.id, battle::BattlePhase::PlayerTurn},
                player.unit.id);
    applyTurnStartStatus(player.unit);
    if (checkBattleEnd() || player.unit.hp <= 0) {
        return;
    }

    const int previous_energy = player.energy;
    player.energy = state_.rules.energyPerTurn;
    if (previous_energy != player.energy) {
        appendEvent(battle::EnergyChanged{player.unit.id, previous_energy, player.energy},
                    player.unit.id);
    }

    drawCards(player, state_.rules.cardsPerTurn, std::nullopt, std::nullopt, std::nullopt);
}

void LocalBattleSession::triggerRelicsForEvent(battle::EntityId owner_id,
                                               content::Relic::Trigger trigger,
                                               std::uint64_t trigger_sequence,
                                               const std::string& card_id) {
    if (!data_ || isFinished()) {
        return;
    }
    auto* owner = findPlayer(owner_id);
    if (owner == nullptr || owner->unit.hp <= 0) {
        return;
    }

    const auto relics_copy = owner->relics;
    for (const auto& relic_id : relics_copy) {
        if (isFinished() || owner->unit.hp <= 0) {
            break;
        }
        const auto* relic = data_->findRelic(relic_id);
        if (relic == nullptr) {
            continue;
        }
        const auto effect = relic->onEvent(trigger, owner->unit.block, card_id);
        if (!effect.has_value()) {
            continue;
        }

        appendEvent(battle::RelicTriggered{owner_id, relic_id, trigger_sequence}, owner_id,
                    std::nullopt, relic_id);

        switch (effect->kind) {
            case content::EffectKind::Block:
                applyBlock(owner->unit, effect->amount, owner_id, std::nullopt, relic_id);
                break;
            case content::EffectKind::Heal:
                applyHeal(owner->unit, effect->amount, owner_id, std::nullopt, relic_id);
                break;
            case content::EffectKind::Draw:
                drawCards(*owner, effect->amount, owner_id, std::nullopt, relic_id);
                break;
            case content::EffectKind::Poison:
                for (auto& enemy : state_.enemies) {
                    if (enemy.unit.hp > 0) {
                        applyPoison(enemy.unit, effect->amount, owner_id, std::nullopt, relic_id);
                    }
                }
                break;
            case content::EffectKind::Damage:
                for (auto& enemy : state_.enemies) {
                    if (enemy.unit.hp > 0) {
                        applyDamage(enemy.unit, effect->amount, owner_id, std::nullopt, relic_id);
                    }
                }
                break;
            case content::EffectKind::RemovePoison:
                for (auto& enemy : state_.enemies) {
                    if (enemy.unit.hp > 0) {
                        removePoison(enemy.unit, effect->amount, owner_id, std::nullopt, relic_id);
                    }
                }
                break;
        }

        if (checkBattleEnd()) {
            break;
        }
    }
}

std::optional<battle::EnemyIntent> LocalBattleSession::computeEnemyIntent(
    const battle::EnemyState& enemy) const {
    if (!data_ || enemy.unit.hp <= 0) {
        return std::nullopt;
    }
    const auto* def = data_->findEnemy(enemy.definitionId);
    if (def == nullptr) {
        return std::nullopt;
    }

    const auto move = def->nextMove(enemy.unit.hp, enemy.actionHistory);
    battle::EnemyIntent intent;
    intent.actionId = move.id;
    intent.type = toIntentType(move.effect.kind);
    intent.amount = move.effect.amount;

    if (move.effect.kind == content::EffectKind::Block) {
        intent.targetIds.push_back(enemy.unit.id);
    } else {
        std::vector<bool> alive_flags;
        alive_flags.reserve(state_.players.size());
        for (const auto& player : state_.players) {
            alive_flags.push_back(player.unit.hp > 0);
        }
        const auto target_idx = content::Enemy::nextPlayer(enemy.actionHistory, alive_flags);
        if (target_idx.has_value() && *target_idx < state_.players.size()) {
            intent.targetIds.push_back(state_.players[*target_idx].unit.id);
        }
    }
    return intent;
}

void LocalBattleSession::refreshEnemyIntents() {
    if (isFinished()) {
        return;
    }
    for (auto& enemy : state_.enemies) {
        const auto next_intent = computeEnemyIntent(enemy);
        if (!intentsEqual(enemy.intent, next_intent)) {
            enemy.intent = next_intent;
            appendEvent(battle::EnemyIntentChanged{enemy.unit.id, enemy.intent}, enemy.unit.id);
        }
    }
}

bool LocalBattleSession::checkBattleEnd() {
    if (state_.phase == battle::BattlePhase::Finished) {
        return true;
    }

    bool any_player_alive = false;
    for (const auto& player : state_.players) {
        if (player.unit.hp > 0) {
            any_player_alive = true;
            break;
        }
    }

    bool any_enemy_alive = false;
    for (const auto& enemy : state_.enemies) {
        if (enemy.unit.hp > 0) {
            any_enemy_alive = true;
            break;
        }
    }

    if (!any_player_alive) {
        state_.outcome = battle::BattleOutcome::Defeat;
        state_.phase = battle::BattlePhase::Finished;
    } else if (!any_enemy_alive) {
        state_.outcome = battle::BattleOutcome::Victory;
        state_.phase = battle::BattlePhase::Finished;
    } else {
        return false;
    }

    for (auto& enemy : state_.enemies) {
        if (enemy.intent.has_value()) {
            enemy.intent = std::nullopt;
            appendEvent(battle::EnemyIntentChanged{enemy.unit.id, std::nullopt}, enemy.unit.id);
        }
    }
    appendEvent(battle::BattleEnded{state_.outcome});
    return true;
}

void LocalBattleSession::startBattle(const battle::BattleConfig& config) {
    state_ = battle::BattleState{};
    state_.rules = config.rules;
    state_.round = 1;
    state_.revision = 1;
    state_.phase = battle::BattlePhase::PlayerTurn;
    state_.outcome = battle::BattleOutcome::Undecided;

    battle::EntityId next_entity_id = 1;
    for (const auto& setup : config.players) {
        battle::PlayerState player;
        player.unit.id = next_entity_id++;
        player.characterId = setup.characterId;
        player.unit.maxHp = setup.maxHp;
        player.unit.hp = setup.initialHp.value_or(setup.maxHp);
        player.unit.block = 0;
        player.unit.poison = 0;
        if (setup.blockRetainPercent.has_value()) {
            player.unit.blockRetainPercent = *setup.blockRetainPercent;
        } else if (data_) {
            if (const auto* hero = data_->findCharacter(setup.characterId)) {
                player.unit.blockRetainPercent = hero->blockRetainPercent;
            }
        }
        player.relics = setup.relics;
        for (const auto& card_id : setup.deck) {
            player.drawPile.push_back(battle::CardInstance{next_card_instance_id_++, card_id});
        }
        state_.players.push_back(std::move(player));
    }

    for (const auto& setup : config.enemies) {
        battle::EnemyState enemy;
        enemy.unit.id = next_entity_id++;
        enemy.definitionId = setup.enemyId;
        int enemy_max_hp = 30;
        if (data_) {
            if (const auto* def = data_->findEnemy(setup.enemyId)) {
                enemy_max_hp = def->maxHp();
            }
        }
        enemy.unit.maxHp = enemy_max_hp;
        enemy.unit.hp = setup.initialHp.value_or(enemy_max_hp);
        enemy.unit.blockRetainPercent = 0;
        state_.enemies.push_back(std::move(enemy));
    }

    pending_batch_.clear();
    const std::uint64_t battle_start_seq = appendEvent(battle::BattleStarted{});

    for (auto& player : state_.players) {
        shuffleDrawPile(player);
    }

    for (const auto& player : state_.players) {
        triggerRelicsForEvent(player.unit.id, content::Relic::Trigger::BattleStart,
                              battle_start_seq);
        if (isFinished()) {
            break;
        }
    }

    if (!isFinished()) {
        for (auto& player : state_.players) {
            runPlayerTurnStart(player);
            if (isFinished()) {
                break;
            }
        }
    }

    if (!isFinished()) {
        refreshEnemyIntents();
    }
    pending_batch_.clear();
}

battle::ValidationResult LocalBattleSession::validateCommand(
    const battle::BattleCommand& command) const {
    if (state_.phase == battle::BattlePhase::NotStarted) {
        return makeError(battle::BattleError::BattleNotStarted, "战斗尚未开始。");
    }
    if (state_.phase == battle::BattlePhase::Finished) {
        return makeError(battle::BattleError::BattleAlreadyFinished, "战斗已经结束，无法继续操作。");
    }
    if (state_.phase != battle::BattlePhase::PlayerTurn) {
        return makeError(battle::BattleError::WrongPhase, "当前不是玩家回合，无法操作。");
    }

    const auto* player = findPlayer(command.playerId);
    if (player == nullptr) {
        return makeError(battle::BattleError::InvalidPlayer, "无效的操作玩家 ID。");
    }
    if (player->unit.hp <= 0) {
        return makeError(battle::BattleError::PlayerDead, "该玩家已阵亡，无法操作。");
    }
    if (player->turnEnded) {
        return makeError(battle::BattleError::TurnAlreadyEnded, "你已结束本回合，请等待下一回合。");
    }

    if (std::holds_alternative<battle::EndTurn>(command.operation)) {
        return makeOk();
    }

    const auto& play = std::get<battle::PlayCard>(command.operation);
    const battle::CardInstance* found_card = nullptr;
    for (const auto& inst : player->hand) {
        if (inst.id == play.cardInstanceId) {
            found_card = &inst;
            break;
        }
    }
    if (found_card == nullptr) {
        return makeError(battle::BattleError::CardNotInHand, "该卡牌不在当前手牌中。");
    }

    const auto* spec = data_ ? data_->findCard(found_card->definitionId) : nullptr;
    if (spec == nullptr) {
        return makeError(battle::BattleError::InvalidContent, "未找到该卡牌的定义。");
    }

    if (player->energy < spec->cost) {
        return makeError(battle::BattleError::NotEnoughEnergy,
                         "能量不足！需要 " + std::to_string(spec->cost) + " 点能量，当前仅有 " +
                             std::to_string(player->energy) + " 点。");
    }

    const auto target_type = toBattleTargetType(spec->target);
    if (target_type == battle::TargetType::SingleEnemy) {
        if (!play.targetId.has_value()) {
            return makeError(battle::BattleError::InvalidTarget,
                             "请先点击一名存活的敌人作为目标。");
        }
        const auto* enemy = findEnemy(*play.targetId);
        if (enemy == nullptr || enemy->unit.hp <= 0) {
            return makeError(battle::BattleError::InvalidTarget,
                             "目标无效或已阵亡，请选择存活的敌人。");
        }
    } else if (target_type == battle::TargetType::None ||
               target_type == battle::TargetType::Self) {
        if (play.targetId.has_value() && *play.targetId != player->unit.id) {
            return makeError(battle::BattleError::InvalidTarget,
                             "该卡牌不需要指定敌方目标。");
        }
    }

    return makeOk();
}

void LocalBattleSession::resolveEnemyTurn() {
    if (isFinished()) {
        return;
    }

    state_.phase = battle::BattlePhase::EnemyTurn;

    for (auto& enemy : state_.enemies) {
        if (isFinished()) {
            break;
        }
        if (enemy.unit.hp <= 0) {
            continue;
        }

        appendEvent(battle::TurnStarted{enemy.unit.id, battle::BattlePhase::EnemyTurn},
                    enemy.unit.id);
        applyTurnStartStatus(enemy.unit);
        if (checkBattleEnd() || enemy.unit.hp <= 0) {
            continue;
        }

        // Recalculate final intent immediately before acting.
        const auto final_intent = computeEnemyIntent(enemy);
        if (!intentsEqual(enemy.intent, final_intent)) {
            enemy.intent = final_intent;
            appendEvent(battle::EnemyIntentChanged{enemy.unit.id, enemy.intent}, enemy.unit.id);
        }

        if (enemy.intent.has_value()) {
            const battle::EnemyIntent action_intent = *enemy.intent;
            appendEvent(battle::EnemyAction{enemy.unit.id, action_intent}, enemy.unit.id);

            const int amount = action_intent.amount.value_or(0);
            if (action_intent.type == battle::EnemyIntentType::Defend) {
                applyBlock(enemy.unit, amount, enemy.unit.id, std::nullopt, std::nullopt);
            } else if (action_intent.type == battle::EnemyIntentType::Attack) {
                for (const auto target_id : action_intent.targetIds) {
                    if (auto* target_unit = findUnit(target_id)) {
                        applyDamage(*target_unit, amount, enemy.unit.id, std::nullopt,
                                    std::nullopt);
                    }
                }
            } else if (action_intent.type == battle::EnemyIntentType::ApplyPoison) {
                for (const auto target_id : action_intent.targetIds) {
                    if (auto* target_unit = findUnit(target_id)) {
                        applyPoison(*target_unit, amount, enemy.unit.id, std::nullopt,
                                    std::nullopt);
                    }
                }
            }

            enemy.actionHistory.push_back(action_intent.actionId);
            enemy.intent = std::nullopt;
            appendEvent(battle::EnemyIntentChanged{enemy.unit.id, std::nullopt}, enemy.unit.id);
        }

        appendEvent(battle::TurnEnded{enemy.unit.id, battle::BattlePhase::EnemyTurn},
                    enemy.unit.id);

        if (checkBattleEnd()) {
            break;
        }
    }

    if (isFinished()) {
        return;
    }

    // Advance to next round's PlayerTurn.
    ++state_.round;
    state_.phase = battle::BattlePhase::PlayerTurn;
    for (auto& player : state_.players) {
        player.turnEnded = false;
    }

    for (auto& player : state_.players) {
        runPlayerTurnStart(player);
        if (isFinished()) {
            break;
        }
    }

    if (!isFinished()) {
        refreshEnemyIntents();
    }
}

battle::ValidationResult LocalBattleSession::submitCommand(
    const battle::BattleCommand& command) {
    const auto status = validateCommand(command);
    if (status.error != battle::BattleError::None) {
        if (feedback_listener_) {
            feedback_listener_(status);
        }
        return status;
    }

    pending_batch_.clear();
    ++state_.revision;

    auto* player = findPlayer(command.playerId);
    if (std::holds_alternative<battle::PlayCard>(command.operation)) {
        const auto& play = std::get<battle::PlayCard>(command.operation);
        auto it = std::find_if(player->hand.begin(), player->hand.end(),
                               [&play](const battle::CardInstance& inst) {
                                   return inst.id == play.cardInstanceId;
                               });
        const battle::CardInstance played_card = *it;
        const auto* spec = data_->findCard(played_card.definitionId);

        // 1. Deduct energy.
        if (spec->cost > 0) {
            const int prev_energy = player->energy;
            player->energy -= spec->cost;
            appendEvent(battle::EnergyChanged{player->unit.id, prev_energy, player->energy},
                        player->unit.id, played_card.id);
        }

        // 2. Remove from hand before resolving effects (prevents reshuffling self).
        player->hand.erase(it);

        std::optional<battle::EntityId> resolved_target = play.targetId;
        if (spec->target == content::CardSpec::Target::Self) {
            resolved_target = player->unit.id;
        } else if (spec->target == content::CardSpec::Target::AllEnemies) {
            resolved_target = std::nullopt;
        }

        // 3. Record CardPlayed.
        const std::uint64_t card_played_seq = appendEvent(
            battle::CardPlayed{player->unit.id, played_card, resolved_target}, player->unit.id,
            played_card.id);

        // 4. Resolve card effects.
        int target_poison = 0;
        if (resolved_target.has_value()) {
            if (const auto* target_unit = findUnit(*resolved_target)) {
                target_poison = target_unit->poison;
            }
        }
        const auto effects = spec->play(player->unit.block, target_poison);

        for (const auto& effect : effects) {
            switch (effect.kind) {
                case content::EffectKind::Block:
                    applyBlock(player->unit, effect.amount, player->unit.id, played_card.id,
                               std::nullopt);
                    break;
                case content::EffectKind::Draw:
                    drawCards(*player, effect.amount, player->unit.id, played_card.id,
                              std::nullopt);
                    break;
                case content::EffectKind::Heal:
                    applyHeal(player->unit, effect.amount, player->unit.id, played_card.id,
                              std::nullopt);
                    break;
                case content::EffectKind::Damage:
                    if (spec->target == content::CardSpec::Target::AllEnemies) {
                        for (auto& enemy : state_.enemies) {
                            if (enemy.unit.hp > 0) {
                                applyDamage(enemy.unit, effect.amount, player->unit.id,
                                            played_card.id, std::nullopt);
                            }
                        }
                    } else if (resolved_target.has_value()) {
                        if (auto* target_unit = findUnit(*resolved_target)) {
                            applyDamage(*target_unit, effect.amount, player->unit.id,
                                        played_card.id, std::nullopt);
                        }
                    }
                    break;
                case content::EffectKind::Poison:
                    if (spec->target == content::CardSpec::Target::AllEnemies) {
                        for (auto& enemy : state_.enemies) {
                            if (enemy.unit.hp > 0) {
                                applyPoison(enemy.unit, effect.amount, player->unit.id,
                                            played_card.id, std::nullopt);
                            }
                        }
                    } else if (resolved_target.has_value()) {
                        if (auto* target_unit = findUnit(*resolved_target)) {
                            applyPoison(*target_unit, effect.amount, player->unit.id,
                                        played_card.id, std::nullopt);
                        }
                    }
                    break;
                case content::EffectKind::RemovePoison:
                    if (resolved_target.has_value()) {
                        if (auto* target_unit = findUnit(*resolved_target)) {
                            removePoison(*target_unit, effect.amount, player->unit.id,
                                         played_card.id, std::nullopt);
                        }
                    }
                    break;
            }
        }

        // 5. Move played card to exhaust or discard pile.
        if (spec->exhaust) {
            player->exhaustPile.push_back(played_card);
            appendEvent(battle::CardExhausted{player->unit.id, played_card}, player->unit.id,
                        played_card.id);
        } else {
            player->discardPile.push_back(played_card);
            appendEvent(battle::CardDiscarded{player->unit.id, played_card}, player->unit.id,
                        played_card.id);
        }

        // 6. Check battle end, then trigger CardPlayed relics and refresh enemy intents.
        if (!checkBattleEnd()) {
            triggerRelicsForEvent(player->unit.id, content::Relic::Trigger::CardPlayed,
                                  card_played_seq, played_card.definitionId);
        }
        if (!isFinished()) {
            refreshEnemyIntents();
        }
    } else {
        // EndTurn.
        player->turnEnded = true;
        const std::uint64_t turn_end_seq = appendEvent(
            battle::TurnEnded{player->unit.id, battle::BattlePhase::PlayerTurn}, player->unit.id);

        triggerRelicsForEvent(player->unit.id, content::Relic::Trigger::TurnEnd, turn_end_seq);

        if (!isFinished()) {
            bool all_alive_ended = true;
            for (const auto& p : state_.players) {
                if (p.unit.hp > 0 && !p.turnEnded) {
                    all_alive_ended = false;
                    break;
                }
            }

            if (all_alive_ended) {
                for (auto& p : state_.players) {
                    if (p.unit.hp <= 0) {
                        continue;
                    }
                    while (!p.hand.empty()) {
                        const auto card = p.hand.back();
                        p.hand.pop_back();
                        p.discardPile.push_back(card);
                        appendEvent(battle::CardDiscarded{p.unit.id, card}, p.unit.id);
                    }
                }
                resolveEnemyTurn();
            } else {
                refreshEnemyIntents();
            }
        }
    }

    if (update_listener_) {
        update_listener_(state_, pending_batch_);
    }
    return makeOk();
}

}  // namespace ui
