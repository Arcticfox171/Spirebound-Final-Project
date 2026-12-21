// Standalone A-module tests. From the repository root:
// c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -IClasses tests/battle_engine_v2_tests.cpp Classes/battle/*.cpp Classes/content/*.cpp -o /tmp/battle_tests.out
// /tmp/battle_tests.out

#include "battle/BattleEngine.h"
#include "content/ContentRegistration.h"
#include "content/GameplayData.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>

namespace {

using namespace battle;
using Effects = std::vector<BattleEffect>;
constexpr int kMaxInt = std::numeric_limits<int>::max();

#define CHECK(...) do { \
    if (!(__VA_ARGS__)) { \
        throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #__VA_ARGS__); \
    } \
} while (false)

bool sameCard(const CardInstance& a, const CardInstance& b) {
    return std::tie(a.id, a.definitionId) == std::tie(b.id, b.definitionId);
}

template <typename T, typename Compare>
bool sameList(const std::vector<T>& a, const std::vector<T>& b, Compare compare) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), compare);
}

bool sameUnit(const UnitState& a, const UnitState& b) {
    return std::tie(a.id, a.hp, a.maxHp, a.block, a.poison, a.blockRetainPercent,
                    a.strength, a.dexterity, a.vulnerable, a.weak, a.metallicize,
                    a.barricade, a.noxiousFumes) ==
           std::tie(b.id, b.hp, b.maxHp, b.block, b.poison, b.blockRetainPercent,
                    b.strength, b.dexterity, b.vulnerable, b.weak, b.metallicize,
                    b.barricade, b.noxiousFumes);
}

bool sameIntent(const EnemyIntent& a, const EnemyIntent& b) {
    return std::tie(a.actionId, a.type, a.targetIds, a.amount, a.estimatedDamageByTarget) ==
           std::tie(b.actionId, b.type, b.targetIds, b.amount, b.estimatedDamageByTarget);
}

bool sameOptionalIntent(const std::optional<EnemyIntent>& a,
                        const std::optional<EnemyIntent>& b) {
    return a.has_value() == b.has_value() && (!a || sameIntent(*a, *b));
}

bool samePlayer(const PlayerState& a, const PlayerState& b) {
    return sameUnit(a.unit, b.unit) &&
           std::tie(a.characterId, a.energy, a.turnEnded, a.relics, a.attacksPlayedThisTurn) ==
           std::tie(b.characterId, b.energy, b.turnEnded, b.relics, b.attacksPlayedThisTurn) &&
           sameList(a.drawPile, b.drawPile, sameCard) &&
           sameList(a.hand, b.hand, sameCard) &&
           sameList(a.discardPile, b.discardPile, sameCard) &&
           sameList(a.exhaustPile, b.exhaustPile, sameCard) &&
           sameList(a.activePowers, b.activePowers, sameCard);
}

bool sameEnemy(const EnemyState& a, const EnemyState& b) {
    return sameUnit(a.unit, b.unit) && sameOptionalIntent(a.intent, b.intent) &&
           std::tie(a.definitionId, a.actionHistory, a.phaseIndex) ==
           std::tie(b.definitionId, b.actionHistory, b.phaseIndex);
}

bool sameState(const BattleState& a, const BattleState& b) {
    return std::tie(a.round, a.revision, a.phase, a.outcome, a.rules.energyPerTurn,
                    a.rules.cardsPerTurn, a.rules.maxHandSize) ==
           std::tie(b.round, b.revision, b.phase, b.outcome, b.rules.energyPerTurn,
                    b.rules.cardsPerTurn, b.rules.maxHandSize) &&
           sameList(a.players, b.players, samePlayer) &&
           sameList(a.enemies, b.enemies, sameEnemy);
}

bool sameEvent(const BattleEvent& a, const BattleEvent& b) {
    if (std::tie(a.sequence, a.revision, a.round, a.sourceId, a.sourceCardInstanceId, a.sourceRelicId) !=
        std::tie(b.sequence, b.revision, b.round, b.sourceId, b.sourceCardInstanceId, b.sourceRelicId) ||
        a.data.index() != b.data.index()) {
        return false;
    }
    return std::visit([&](const auto& x) {
        using T = std::decay_t<decltype(x)>;
        const auto& y = std::get<T>(b.data);
        if constexpr (std::is_same_v<T, BattleStarted> || std::is_same_v<T, VictoryDecided>) {
            return true;
        } else if constexpr (std::is_same_v<T, TurnStarted> || std::is_same_v<T, TurnEnded>) {
            return std::tie(x.unitId, x.phase) == std::tie(y.unitId, y.phase);
        } else if constexpr (std::is_same_v<T, CardPlayed>) {
            return x.playerId == y.playerId && sameCard(x.card, y.card) && x.targetId == y.targetId;
        } else if constexpr (std::is_same_v<T, CardDrawn> || std::is_same_v<T, CardDiscarded> ||
                             std::is_same_v<T, CardExhausted> || std::is_same_v<T, PowerActivated>) {
            return x.playerId == y.playerId && sameCard(x.card, y.card);
        } else if constexpr (std::is_same_v<T, AttackCountChanged>) {
            return std::tie(x.playerId, x.previousCount, x.currentCount) ==
                   std::tie(y.playerId, y.previousCount, y.currentCount);
        } else if constexpr (std::is_same_v<T, DeckShuffled>) {
            return std::tie(x.playerId, x.cardCount) == std::tie(y.playerId, y.cardCount);
        } else if constexpr (std::is_same_v<T, EnergyChanged>) {
            return std::tie(x.playerId, x.previousEnergy, x.currentEnergy) ==
                   std::tie(y.playerId, y.previousEnergy, y.currentEnergy);
        } else if constexpr (std::is_same_v<T, DamageDealt>) {
            return std::tie(x.targetId, x.incomingDamage, x.blockAbsorbed, x.hpLost) ==
                   std::tie(y.targetId, y.incomingDamage, y.blockAbsorbed, y.hpLost);
        } else if constexpr (std::is_same_v<T, BlockGained> || std::is_same_v<T, BlockLost> ||
                             std::is_same_v<T, HpHealed>) {
            return std::tie(x.targetId, x.amount) == std::tie(y.targetId, y.amount);
        } else if constexpr (std::is_same_v<T, HpLost>) {
            return std::tie(x.targetId, x.amount, x.cause) == std::tie(y.targetId, y.amount, y.cause);
        } else if constexpr (std::is_same_v<T, PoisonChanged>) {
            return std::tie(x.targetId, x.previousStacks, x.currentStacks) ==
                   std::tie(y.targetId, y.previousStacks, y.currentStacks);
        } else if constexpr (std::is_same_v<T, StatusChanged>) {
            return std::tie(x.targetId, x.type, x.previousValue, x.currentValue) ==
                   std::tie(y.targetId, y.type, y.previousValue, y.currentValue);
        } else if constexpr (std::is_same_v<T, RelicTriggered>) {
            return std::tie(x.ownerId, x.relicId, x.triggerSequence) ==
                   std::tie(y.ownerId, y.relicId, y.triggerSequence);
        } else if constexpr (std::is_same_v<T, EnemyIntentChanged>) {
            return x.enemyId == y.enemyId && sameOptionalIntent(x.intent, y.intent);
        } else if constexpr (std::is_same_v<T, EnemyAction>) {
            return x.enemyId == y.enemyId && sameIntent(x.intent, y.intent);
        } else if constexpr (std::is_same_v<T, EnemyPhaseChanged>) {
            return std::tie(x.enemyId, x.previousPhase, x.currentPhase) ==
                   std::tie(y.enemyId, y.previousPhase, y.currentPhase);
        } else if constexpr (std::is_same_v<T, UnitDied>) {
            return x.unitId == y.unitId;
        } else {
            static_assert(std::is_same_v<T, BattleEnded>);
            return x.outcome == y.outcome;
        }
    }, a.data);
}

template <typename T>
std::vector<T> eventsOf(const BattleResult& result) {
    std::vector<T> events;
    for (const auto& event : result.events) {
        if (const auto* data = std::get_if<T>(&event.data)) {
            events.push_back(*data);
        }
    }
    return events;
}

template <typename T>
std::size_t eventIndex(const BattleResult& result, std::size_t occurrence = 0) {
    for (std::size_t i = 0; i < result.events.size(); ++i) {
        if (std::holds_alternative<T>(result.events[i].data)) {
            if (occurrence == 0) {
                return i;
            }
            --occurrence;
        }
    }
    throw std::runtime_error("expected event not found");
}

std::set<CardInstanceId> cardIds(const BattleState& state) {
    std::set<CardInstanceId> ids;
    for (const auto& player : state.players) {
        for (const auto* pile : {&player.drawPile, &player.hand, &player.discardPile,
                                &player.exhaustPile, &player.activePowers}) {
            for (const auto& card : *pile) {
                CHECK(card.id != 0 && !card.definitionId.empty());
                CHECK(ids.insert(card.id).second);
            }
        }
        CHECK(player.hand.size() <= static_cast<std::size_t>(state.rules.maxHandSize));
    }
    return ids;
}

void checkSuccess(const BattleEngine& engine, const BattleResult& result,
                  std::uint64_t revision, std::size_t previousLogSize) {
    if (!result.status.succeeded()) {
        throw std::runtime_error("unexpected battle failure: " + result.status.message);
    }
    CHECK(result.state.revision == revision);
    CHECK(sameState(result.state, engine.getState()));
    CHECK(sameState(result.state, engine.getSnapshot()));
    CHECK(engine.getLog().size() == previousLogSize + result.events.size());
    for (std::size_t i = 0; i < result.events.size(); ++i) {
        const auto& event = result.events[i];
        CHECK(event.sequence == previousLogSize + i + 1);
        CHECK(event.revision == revision);
        CHECK(sameEvent(event, engine.getLog()[previousLogSize + i]));
    }
    CHECK(engine.isFinished() == (result.state.phase == BattlePhase::Finished));
    if (engine.isFinished()) {
        CHECK(result.state.outcome != BattleOutcome::Undecided);
        CHECK(!result.events.empty());
        CHECK(std::holds_alternative<BattleEnded>(result.events.back().data));
        CHECK(std::all_of(result.state.enemies.begin(), result.state.enemies.end(),
                          [](const auto& enemy) { return !enemy.intent; }));
    }
}

BattleResult start(BattleEngine& engine, const BattleConfig& config) {
    auto result = engine.startBattle(config);
    checkSuccess(engine, result, 1, 0);
    std::set<CardInstanceId> expected;
    CardInstanceId next = 0;
    for (const auto& player : config.players) {
        for (std::size_t i = 0; i < player.deck.size(); ++i) {
            expected.insert(++next);
        }
    }
    CHECK(cardIds(result.state) == expected);
    return result;
}

BattleResult execute(BattleEngine& engine, const BattleCommand& command) {
    const auto ids = cardIds(engine.getState());
    const auto revision = engine.getState().revision;
    const auto logSize = engine.getLog().size();
    CHECK(engine.validate(command).succeeded());
    auto result = engine.execute(command);
    checkSuccess(engine, result, revision + 1, logSize);
    CHECK(cardIds(result.state) == ids);
    return result;
}

CardInstanceId inHand(const BattleEngine& engine, EntityId player, const CardId& id) {
    const auto& hand = engine.getState().players.at(player - 1).hand;
    const auto it = std::find_if(hand.begin(), hand.end(), [&](const auto& card) {
        return card.definitionId == id;
    });
    if (it == hand.end()) {
        throw std::runtime_error("missing card in hand: " + id);
    }
    return it->id;
}

BattleResult play(BattleEngine& engine, EntityId player, const CardId& id,
                  std::optional<EntityId> target = std::nullopt) {
    return execute(engine, {player, PlayCard{inHand(engine, player, id), target}});
}

BattleResult end(BattleEngine& engine, EntityId player = 1) {
    return execute(engine, {player, EndTurn{}});
}

template <typename Operation>
void expectFailure(BattleEngine& engine, BattleError expected, Operation operation) {
    const auto before = engine.getSnapshot();
    const auto log = engine.getLog();
    const auto result = operation();
    CHECK(result.status.error == expected);
    CHECK(!result.status.message.empty() && result.events.empty());
    CHECK(sameState(before, result.state));
    CHECK(sameState(before, engine.getState()));
    CHECK(sameList(log, engine.getLog(), sameEvent));
}

void reject(BattleEngine& engine, const BattleCommand& command, BattleError error) {
    const auto validation = engine.validate(command);
    CHECK(validation.error == (error == BattleError::InvalidContent ? BattleError::None : error));
    expectFailure(engine, error, [&] { return engine.execute(command); });
}

CardDefinition fixedCard(CardId id, Effects effects = {}, CardType type = CardType::Skill,
                         TargetType target = TargetType::None, int cost = 0, bool exhaust = false) {
    return {std::move(id), "Test card", "", type, cost, target, exhaust,
            [effects = std::move(effects)](const BattleState&, EntityId,
                                           const CardInstance&, std::optional<EntityId>) {
                return effects;
            }};
}

EnemyDefinition idleEnemy(EnemyId id = "idle", int hp = 100) {
    return {std::move(id), "Idle enemy", hp,
            [](const BattleState&, const EnemyState&) {
                return EnemyIntent{"idle", EnemyIntentType::Other, {}};
            },
            [](const BattleState&, const EnemyState&, const EnemyIntent&) { return Effects{}; }};
}

EnemyDefinition attackingEnemy(EnemyId id, int hp, int amount) {
    return {std::move(id), "Attacking enemy", hp,
            [amount](const BattleState& state, const EnemyState&) {
                EnemyIntent intent{"hit", EnemyIntentType::Attack, {}, amount, {-42}};
                for (const auto& player : state.players) {
                    if (player.unit.hp > 0) {
                        intent.targetIds.push_back(player.unit.id);
                    }
                }
                return intent;
            },
            [](const BattleState&, const EnemyState&, const EnemyIntent& intent) {
                Effects effects;
                for (auto id : intent.targetIds) {
                    effects.push_back({Damage{id, intent.amount.value()}});
                }
                return effects;
            }};
}

RelicDefinition fixedRelic(RelicId id, RelicTrigger trigger, Effects effects) {
    return {std::move(id), "Test relic", "", {trigger},
            [effects = std::move(effects)](const BattleState&, EntityId, const BattleEvent&) {
                return effects;
            }};
}

ContentRegistry baseRegistry() {
    ContentRegistry registry;
    CHECK(registry.registerCharacter({"hero", "Hero", "", 100, 0, {}, {}}));
    CHECK(registry.registerEnemy(idleEnemy()));
    return registry;
}

PlayerSetup player(std::vector<CardId> deck = {}, std::vector<RelicId> relics = {}) {
    return {"hero", 100, std::nullopt, std::move(deck), std::move(relics)};
}

BattleConfig configFor(PlayerSetup setup, std::vector<EnemySetup> enemies = {{"idle"}}) {
    BattleConfig config;
    config.players.push_back(std::move(setup));
    config.enemies = std::move(enemies);
    config.rules = {10, 10, 10};
    return config;
}

void testRegistryAndConfig() {
    auto registry = baseRegistry();
    const auto power = fixedCard("power", {}, CardType::Power, TargetType::Self);
    CHECK(registry.registerCard(power));
    CHECK(!registry.registerCard(power));
    auto invalidCard = power;
    invalidCard.id = "invalid";
    invalidCard.exhaust = true;
    CHECK(!registry.registerCard(invalidCard));
    invalidCard.exhaust = false;
    invalidCard.type = static_cast<CardType>(99);
    CHECK(!registry.registerCard(invalidCard));
    invalidCard.type = CardType::Skill;
    invalidCard.targetType = static_cast<TargetType>(99);
    CHECK(!registry.registerCard(invalidCard));
    invalidCard.targetType = TargetType::Self;
    invalidCard.cost = -1;
    CHECK(!registry.registerCard(invalidCard));
    invalidCard.cost = 0;
    invalidCard.generateEffects = {};
    CHECK(!registry.registerCard(invalidCard));
    CHECK(!registry.findCard("invalid"));
    CHECK(!registry.registerCard(fixedCard("")));
    CHECK(!registry.findCard("power")->get().exhaust);

    auto relic = fixedRelic("timing", RelicTrigger::OpeningTurn, {});
    relic.triggers = {RelicTrigger::BattleStarted, RelicTrigger::OpeningTurn,
                      RelicTrigger::CardPlayed, RelicTrigger::TurnEnded, RelicTrigger::Victory};
    CHECK(registry.registerRelic(relic));
    CHECK(!registry.registerRelic(relic));
    relic.id = "invalid";
    relic.triggers.push_back(RelicTrigger::Victory);
    CHECK(!registry.registerRelic(relic));
    relic.triggers = {static_cast<RelicTrigger>(99)};
    CHECK(!registry.registerRelic(relic));
    relic.triggers.clear();
    CHECK(!registry.registerRelic(relic));
    relic.triggers = {RelicTrigger::Victory};
    relic.generateEffects = {};
    CHECK(!registry.registerRelic(relic));

    auto enemy = idleEnemy("invalid");
    enemy.maxHp = 0;
    CHECK(!registry.registerEnemy(enemy));
    enemy.maxHp = 10;
    enemy.generateIntent = {};
    CHECK(!registry.registerEnemy(enemy));
    enemy = idleEnemy("invalid");
    enemy.generateEffects = {};
    CHECK(!registry.registerEnemy(enemy));
    enemy = idleEnemy("phase");
    enemy.checkPhaseTransition = [](const BattleState&, const EnemyState&, int) {
        return std::optional<EnemyPhaseTransition>{};
    };
    CHECK(registry.registerEnemy(enemy));
    CHECK(!registry.registerEnemy(enemy));
    CHECK(!registry.registerCharacter({"bad", "", "", 0, 0, {}, {}}));
    CHECK(!registry.registerCharacter({"bad", "", "", 10, 101, {}, {}}));
    CHECK(!registry.registerCharacter({"bad", "", "", 10, 0, {""}, {}}));
    CHECK(!registry.registerCharacter({"bad", "", "", 10, 0, {}, {"r", "r"}}));
    CHECK(registry.registerCharacter({"missing", "", "", 10, 0, {"not-registered"}, {}}));
    CHECK(registry.registerCharacter({"missing-relic", "", "", 10, 0, {}, {"not-registered"}}));
    CHECK(registry.registerCharacter({"retainer", "", "", 10, 50, {"power"}, {"timing"}}));

    BattleEngine engine(std::move(registry));
    reject(engine, {1, EndTurn{}}, BattleError::BattleNotStarted);
    auto config = configFor(player({"power"}, {"timing"}));
    auto failsStart = [&](BattleConfig bad, BattleError error) {
        expectFailure(engine, error, [&] { return engine.startBattle(bad); });
    };
    auto bad = config;
    bad.players.clear();
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.players.resize(3, player());
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.enemies.clear();
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.rules.maxHandSize = 0;
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.players[0].initialHp = 101;
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.players[0].blockRetainPercent = -1;
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.players[0].relics.push_back("timing");
    failsStart(bad, BattleError::InvalidConfig);
    bad = config;
    bad.players[0].characterId = "missing";
    failsStart(bad, BattleError::InvalidContent);
    bad.players[0].characterId = "missing-relic";
    failsStart(bad, BattleError::InvalidContent);
    bad = config;
    bad.players[0].deck.push_back("not-registered");
    failsStart(bad, BattleError::InvalidContent);
    bad = config;
    bad.enemies[0].enemyId = "not-registered";
    failsStart(bad, BattleError::InvalidContent);
    bad = config;
    bad.enemies[0].initialHp = 0;
    failsStart(bad, BattleError::InvalidConfig);

    config.players[0].characterId = "retainer";
    config.players[0].deck.clear();
    config.players[0].relics.clear();
    config.players[0].maxHp = 20;
    config.players[0].initialHp = 13;
    const auto result = start(engine, config);
    CHECK(result.state.players[0].unit.hp == 13);
    CHECK(result.state.players[0].unit.maxHp == 20);
    CHECK(result.state.players[0].unit.blockRetainPercent == 50);
    CHECK(result.state.players[0].hand.empty() && result.state.players[0].relics.empty());
    expectFailure(engine, BattleError::BattleAlreadyStarted, [&] { return engine.startBattle(config); });
}

void testV1Combat() {
    auto registry = baseRegistry();
    CHECK(registry.registerEnemy(attackingEnemy("attacker", 50, 7)));
    CHECK(registry.registerCard(fixedCard("block", {{GainBlock{1, 9}}},
                                          CardType::Skill, TargetType::Self, 1)));
    CHECK(registry.registerCard(fixedCard("attack", {{Damage{2, 6}}},
                                          CardType::Attack, TargetType::SingleEnemy, 1)));
    CHECK(registry.registerCard(fixedCard("poison", {{ApplyPoison{2, 3}}}, CardType::Skill,
                                          TargetType::SingleEnemy, 1, true)));
    CHECK(registry.registerCard(fixedCard("heal", {{Heal{1, 10}}, {DrawCards{1, 4}}},
                                          CardType::Skill, TargetType::Self, 1)));
    auto config = configFor(player({"attack", "block", "poison", "attack", "heal"}), {{"attacker"}});
    config.rules = {3, 5, 5};
    config.players[0].maxHp = 20;
    config.players[0].initialHp = 18;
    config.players[0].blockRetainPercent = 50;
    BattleEngine engine(std::move(registry));
    auto started = start(engine, config);
    CHECK(eventIndex<BattleStarted>(started) == 0);
    CHECK(eventIndex<DeckShuffled>(started) == 1);
    CHECK(started.state.players[0].hand.size() == 5);
    CHECK(started.state.enemies[0].intent->amount == 7);
    const auto attack = inHand(engine, 1, "attack");
    reject(engine, {0, EndTurn{}}, BattleError::InvalidPlayer);
    reject(engine, {1, PlayCard{999, 2}}, BattleError::CardNotInHand);
    reject(engine, {1, PlayCard{attack, 1}}, BattleError::InvalidTarget);
    reject(engine, {1, PlayCard{attack, std::nullopt}}, BattleError::InvalidTarget);
    reject(engine, {1, PlayCard{inHand(engine, 1, "block"), 1}}, BattleError::InvalidTarget);
    play(engine, 1, "block");
    play(engine, 1, "attack", 2);
    auto poisoned = play(engine, 1, "poison", 2);
    CHECK(poisoned.state.players[0].energy == 0);
    CHECK(poisoned.state.players[0].exhaustPile.size() == 1);
    CHECK(poisoned.state.enemies[0].unit.hp == 44);
    reject(engine, {1, PlayCard{inHand(engine, 1, "heal"), std::nullopt}},
           BattleError::NotEnoughEnergy);
    const auto next = end(engine);
    CHECK(next.state.round == 2 && next.state.phase == BattlePhase::PlayerTurn);
    CHECK(next.state.players[0].unit.hp == 18 && next.state.players[0].unit.block == 1);
    CHECK(next.state.players[0].energy == 3 && next.state.players[0].hand.size() == 4);
    CHECK(next.state.enemies[0].unit.hp == 41 && next.state.enemies[0].unit.poison == 2);
    CHECK(next.state.enemies[0].actionHistory == std::vector<std::string>{"hit"});
    CHECK(eventsOf<DamageDealt>(next).front().blockAbsorbed == 7);
    CHECK(eventsOf<HpLost>(next).front().cause == HpLossCause::Poison);
    CHECK(eventsOf<DeckShuffled>(next).size() == 1);
    const auto heal = play(engine, 1, "heal");
    CHECK(heal.state.players[0].unit.hp == 20);
    CHECK(eventsOf<HpHealed>(heal).front().amount == 2);
    CHECK(heal.state.players[0].hand.size() == 3); // the played card is unavailable during DrawCards
    CHECK(heal.state.players[0].exhaustPile.size() == 1);
    CHECK(started.state.players[0].hand.size() == 5 && started.state.enemies[0].unit.hp == 50);
}

void testSourceAndV1Effects() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("setup", {
        {ApplyStatus{1, StatusType::Strength, 4}}, {ApplyStatus{1, StatusType::Dexterity, 3}},
        {ApplyStatus{1, StatusType::Weak, 1}}, {ApplyStatus{2, StatusType::Strength, 2}},
        {ApplyStatus{2, StatusType::Dexterity, 4}}, {ApplyStatus{3, StatusType::Vulnerable, 1}},
        {ApplyPoison{3, 5}}, {RemovePoison{3, 3}}, {GainBlock{3, 2}},
        {DrawCards{2, 3}}, {GainEnergy{2, 2}}
    })));
    CHECK(registry.registerCard(fixedCard("override", {
        {Damage{3, 4}, 2}, {Damage{3, 4}}, {GainBlock{1, 3}, 2},
        {GainBlock{1, 3}}, {GainBlock{2, 3}}, {LoseHp{3, 2}}, {RemovePoison{3, 99}}
    }, CardType::Attack)));
    CHECK(registry.registerCard({"unit", "", "", CardType::Skill, 0, TargetType::SingleUnit, false,
        [](const BattleState&, EntityId, const CardInstance&, std::optional<EntityId> target) {
            return Effects{{GainBlock{target.value(), 1}}};
        }}));
    CHECK(registry.registerRelic({"raw", "", "", {RelicTrigger::CardPlayed},
        [](const BattleState&, EntityId, const BattleEvent& event) {
            if (std::get<CardPlayed>(event.data).card.definitionId == "override") {
                return Effects{{Damage{3, 4}}, {GainBlock{1, 3}}};
            }
            return Effects{};
        }}));
    auto config = configFor(player({"setup", "override"}, {"raw"}));
    config.players.push_back(player(std::vector<CardId>(4, "unit")));
    config.rules = {3, 2, 3};
    BattleEngine engine(std::move(registry));
    start(engine, config);
    const auto setup = play(engine, 1, "setup");
    CHECK(setup.state.enemies[0].unit.poison == 2);
    CHECK(setup.state.players[1].hand.size() == 3 && setup.state.players[1].drawPile.size() == 1);
    CHECK(setup.state.players[1].energy == 5 && eventsOf<CardDrawn>(setup).size() == 1);
    const auto hit = play(engine, 1, "override");
    const auto damage = eventsOf<DamageDealt>(hit);
    CHECK(damage.size() == 3);
    CHECK(damage[0].incomingDamage == 7 && damage[0].blockAbsorbed == 2);
    CHECK(hit.events[eventIndex<DamageDealt>(hit)].sourceId == 2);
    CHECK(damage[1].incomingDamage == 8);
    CHECK(damage[2].incomingDamage == 4); // relic damage has no card-attack modifier
    CHECK(hit.state.players[0].unit.block == 12 && hit.state.players[1].unit.block == 3);
    CHECK(hit.state.enemies[0].unit.hp == 81 && hit.state.enemies[0].unit.poison == 0);
    reject(engine, {2, PlayCard{inHand(engine, 2, "unit"), 999}}, BattleError::InvalidTarget);
    CHECK(play(engine, 2, "unit", 2).state.players[1].unit.block == 8);
    CHECK(play(engine, 2, "unit", 1).state.players[0].unit.block == 13);
    CHECK(play(engine, 2, "unit", 3).state.enemies[0].unit.block == 1);
}

void testStatusesAndCardDamage() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("buff", {
        {ApplyStatus{1, StatusType::Strength, 2}}, {ApplyStatus{1, StatusType::Strength, 1}},
        {ApplyStatus{1, StatusType::Dexterity, 2}}, {ApplyStatus{1, StatusType::Dexterity, 2}},
        {ApplyStatus{1, StatusType::Weak, 2}}, {ApplyStatus{1, StatusType::Weak, 1}},
        {ApplyStatus{1, StatusType::Vulnerable, 2}}, {ApplyStatus{1, StatusType::Vulnerable, 1}},
        {ApplyStatus{1, StatusType::Metallicize, 3}}, {ApplyStatus{1, StatusType::Metallicize, 2}},
        {ApplyStatus{1, StatusType::Barricade, 1}}, {ApplyStatus{1, StatusType::Barricade, 2}},
        {ApplyStatus{1, StatusType::NoxiousFumes, 2}}, {ApplyStatus{1, StatusType::NoxiousFumes, 1}},
        {ApplyStatus{1, StatusType::Strength, 0}}, {ApplyStatus{2, StatusType::Vulnerable, 2}},
        {ApplyPoison{1, 2}}, {ApplyPoison{2, 4}}
    }, CardType::Power, TargetType::Self)));
    CHECK(registry.registerCard(fixedCard("mixed", {
        {Damage{2, 4}}, {Damage{3, 4}}, {Damage{3, 1}}, {Damage{2, 0}},
        {LoseHp{2, 2}}, {GainBlock{1, 3}}, {GainBlock{1, 4, false}},
        {GainBlock{1, 0}}, {GainBlock{3, 3}}
    }, CardType::Attack)));
    CHECK(registry.registerCard(fixedCard("skill-damage", {{Damage{2, 4}}})));
    BattleEngine engine(std::move(registry));
    auto config = configFor(player({"buff", "mixed", "skill-damage"}), {{"idle"}, {"idle"}});
    const auto started = start(engine, config);
    const auto buff = play(engine, 1, "buff");
    const auto& unit = buff.state.players[0].unit;
    CHECK(unit.strength == 3 && unit.dexterity == 4 && unit.weak == 3 && unit.vulnerable == 3);
    CHECK(unit.metallicize == 5 && unit.barricade && unit.noxiousFumes == 3);
    CHECK(unit.blockRetainPercent == 0);
    CHECK(eventsOf<StatusChanged>(buff).size() == 14);
    CHECK(eventsOf<PowerActivated>(buff).size() == 1);
    CHECK(eventsOf<AttackCountChanged>(buff).empty());

    const auto mixed = play(engine, 1, "mixed");
    const auto damage = eventsOf<DamageDealt>(mixed);
    CHECK(damage.size() == 3);
    CHECK(damage[0].incomingDamage == 7); // (4 + 3) * (100 - 25 + 25)%
    CHECK(damage[1].incomingDamage == 5); // floor(7 * 75%)
    CHECK(damage[2].incomingDamage == 3); // floor(4 * 75%)
    CHECK(mixed.state.players[0].unit.block == 11);
    CHECK(mixed.state.enemies[0].unit.hp == 91 && mixed.state.enemies[1].unit.hp == 92);
    CHECK(mixed.state.enemies[1].unit.block == 3);
    CHECK(mixed.state.players[0].attacksPlayedThisTurn == 1);
    CHECK(eventIndex<CardPlayed>(mixed) < eventIndex<AttackCountChanged>(mixed));
    CHECK(eventIndex<AttackCountChanged>(mixed) < eventIndex<DamageDealt>(mixed));
    const auto skill = play(engine, 1, "skill-damage");
    CHECK(eventsOf<DamageDealt>(skill).front().incomingDamage == 4);
    CHECK(skill.state.enemies[0].unit.hp == 87);
    CHECK(skill.state.players[0].attacksPlayedThisTurn == 1);

    const auto turn = end(engine);
    const auto& after = turn.state.players[0].unit;
    CHECK(after.hp == 98 && after.poison == 1 && after.block == 16);
    CHECK(after.strength == 3 && after.dexterity == 4 && after.metallicize == 5);
    CHECK(after.barricade && after.noxiousFumes == 3 && after.weak == 2 && after.vulnerable == 2);
    CHECK(turn.state.enemies[0].unit.hp == 83 && turn.state.enemies[0].unit.poison == 6);
    CHECK(turn.state.enemies[0].unit.vulnerable == 1);
    CHECK(turn.state.enemies[1].unit.poison == 3 && turn.state.enemies[1].unit.block == 0);
    CHECK(turn.state.players[0].attacksPlayedThisTurn == 0);
    CHECK(eventIndex<TurnEnded>(turn) < eventIndex<BlockGained>(turn));
    CHECK(eventIndex<BlockGained>(turn) < eventIndex<StatusChanged>(turn));
    CHECK(eventIndex<AttackCountChanged>(turn) < eventIndex<TurnStarted>(turn, 2));
    const auto reset = eventsOf<AttackCountChanged>(turn).front();
    CHECK(reset.previousCount == 1 && reset.currentCount == 0);
    const auto turn3 = end(engine);
    CHECK(turn3.state.players[0].unit.hp == 97 && turn3.state.players[0].unit.block == 21);
    CHECK(turn3.state.players[0].unit.poison == 0);
    CHECK(turn3.state.enemies[0].unit.vulnerable == 0);
    const auto turn4 = end(engine);
    CHECK(turn4.state.players[0].unit.weak == 0 && turn4.state.players[0].unit.vulnerable == 0);
    const auto turn5 = end(engine);
    CHECK(turn5.state.players[0].unit.weak == 0 && turn5.state.players[0].unit.vulnerable == 0);
    CHECK(eventsOf<StatusChanged>(turn5).empty());
    CHECK(started.state.players[0].unit.strength == 0);
}

void testIntentAndEnemyStatuses() {
    auto registry = baseRegistry();
    auto enemy = attackingEnemy("multi", 100, 5);
    enemy.generateEffects = [](const BattleState&, const EnemyState& self,
                               const EnemyIntent& intent) {
        Effects result;
        for (const auto target : intent.targetIds) {
            result.push_back({Damage{target, intent.amount.value()}});
        }
        result.push_back({GainBlock{self.unit.id, 2}});
        return result;
    };
    CHECK(registry.registerEnemy(enemy));
    CHECK(registry.registerCard(fixedCard("weak", {{ApplyStatus{3, StatusType::Weak, 2}}})));
    CHECK(registry.registerCard(fixedCard("boost", {
        {ApplyStatus{3, StatusType::Strength, 2}}, {ApplyStatus{1, StatusType::Vulnerable, 2}},
        {ApplyStatus{3, StatusType::Metallicize, 4}}, {ApplyStatus{3, StatusType::Dexterity, 3}},
        {ApplyStatus{3, StatusType::Barricade, 1}}, {GainBlock{3, 2}}
    })));
    CHECK(registry.registerCard(fixedCard("zero", {{ApplyStatus{3, StatusType::Weak, 0}}})));
    CHECK(registry.registerCard(fixedCard("ally", {{GainBlock{2, 3}}}, CardType::Skill,
                                          TargetType::SingleAlly)));
    CHECK(registry.registerCard(fixedCard("ally-dex", {{ApplyStatus{2, StatusType::Dexterity, 4}}})));
    CHECK(registry.registerCard(fixedCard("own-block", {{GainBlock{2, 3}}},
                                          CardType::Skill, TargetType::Self)));
    auto config = configFor(player({"weak", "boost", "zero", "ally", "ally-dex"}), {{"multi"}});
    config.players.push_back(player({"own-block"}));
    config.players[1].blockRetainPercent = 100;
    BattleEngine engine(std::move(registry));
    const auto started = start(engine, config);
    const auto& initial = *started.state.enemies[0].intent;
    CHECK(initial.targetIds == std::vector<EntityId>{1, 2});
    CHECK(initial.amount == 5 && initial.estimatedDamageByTarget == std::vector<int>{5, 5});
    const auto weakened = play(engine, 1, "weak");
    CHECK(weakened.state.enemies[0].intent->estimatedDamageByTarget == std::vector<int>{3, 3});
    CHECK(eventsOf<EnemyIntentChanged>(weakened).size() == 1);
    const auto boosted = play(engine, 1, "boost");
    CHECK(boosted.state.enemies[0].intent->estimatedDamageByTarget == std::vector<int>{7, 5});
    CHECK(eventsOf<EnemyIntentChanged>(boosted).size() == 1);
    CHECK(eventsOf<EnemyIntentChanged>(boosted)[0].intent->amount == 5);
    const auto unchanged = play(engine, 1, "zero");
    CHECK(eventsOf<EnemyIntentChanged>(unchanged).empty() && eventsOf<StatusChanged>(unchanged).empty());
    play(engine, 1, "ally-dex");
    reject(engine, {1, PlayCard{inHand(engine, 1, "ally"), 1}}, BattleError::InvalidTarget);
    const auto ally = play(engine, 1, "ally", 2);
    CHECK(ally.state.players[1].unit.block == 3); // granting block to an ally does not use their dexterity
    const auto own = play(engine, 2, "own-block");
    CHECK(own.state.players[1].unit.block == 10);
    const auto ended = end(engine, 1);
    CHECK(ended.state.round == 1 && ended.state.players[0].turnEnded);
    CHECK(ended.state.players[0].unit.vulnerable == 1);
    reject(engine, {1, EndTurn{}}, BattleError::TurnAlreadyEnded);
    const auto round2 = end(engine, 2);
    const auto action = eventsOf<EnemyAction>(round2).front();
    const auto hits = eventsOf<DamageDealt>(round2);
    CHECK(action.intent.amount == 5 && action.intent.estimatedDamageByTarget == std::vector<int>{7, 5});
    CHECK(hits.size() == 2);
    for (std::size_t i = 0; i < hits.size(); ++i) {
        CHECK(hits[i].targetId == action.intent.targetIds[i]);
        CHECK(hits[i].incomingDamage == action.intent.estimatedDamageByTarget[i]);
    }
    CHECK(hits[1].blockAbsorbed == 5 && hits[1].hpLost == 0);
    CHECK(round2.state.players[0].unit.hp == 93 && round2.state.players[1].unit.block == 5);
    CHECK(round2.state.enemies[0].unit.block == 8);
    CHECK(round2.state.enemies[0].unit.weak == 1);
    CHECK(round2.state.enemies[0].unit.strength == 2 && round2.state.enemies[0].unit.dexterity == 3);
    CHECK(round2.state.enemies[0].actionHistory == std::vector<std::string>{"hit"});
    end(engine, 1);
    const auto round3 = end(engine, 2);
    CHECK(round3.state.enemies[0].unit.weak == 0);
    CHECK(round3.state.enemies[0].unit.block == 14); // barricade keeps the old block
    CHECK(round3.state.enemies[0].intent->estimatedDamageByTarget == std::vector<int>{7, 7});
}

void testZeroAndWideDamage() {
    auto registry = baseRegistry();
    CHECK(registry.registerEnemy(attackingEnemy("tiny", 100, 1)));
    CHECK(registry.registerCard(fixedCard("weak", {{ApplyStatus{2, StatusType::Weak, 1}}})));
    BattleEngine engine(registry);
    start(engine, configFor(player({"weak"}), {{"tiny"}}));
    const auto result = play(engine, 1, "weak");
    CHECK(result.state.enemies[0].intent->estimatedDamageByTarget == std::vector<int>{0});
    const auto turn = end(engine);
    CHECK(eventsOf<EnemyAction>(turn).front().intent.estimatedDamageByTarget == std::vector<int>{0});
    CHECK(eventsOf<DamageDealt>(turn).front().incomingDamage == 0);
    CHECK(turn.state.players[0].unit.hp == 100);

    auto unknownAmount = attackingEnemy("unknown-amount", 100, 4);
    unknownAmount.generateIntent = [](const BattleState&, const EnemyState&) {
        return EnemyIntent{"attack", EnemyIntentType::Attack, {1}, std::nullopt, {100}};
    };
    unknownAmount.generateEffects = [](const BattleState&, const EnemyState&, const EnemyIntent&) {
        return Effects{{Damage{1, 4}}};
    };
    CHECK(registry.registerEnemy(unknownAmount));
    BattleEngine unknown(registry);
    const auto noAmount = start(unknown, configFor(player({"weak"}), {{"unknown-amount"}}));
    CHECK(!noAmount.state.enemies[0].intent->amount);
    CHECK(noAmount.state.enemies[0].intent->estimatedDamageByTarget.empty());
    play(unknown, 1, "weak");
    const auto unknownTurn = end(unknown);
    CHECK(eventsOf<EnemyAction>(unknownTurn).front().intent.estimatedDamageByTarget.empty());
    CHECK(eventsOf<DamageDealt>(unknownTurn).front().incomingDamage == 3);

    CHECK(registry.registerEnemy(idleEnemy("wide", kMaxInt)));
    CHECK(registry.registerCard(fixedCard("setup", {
        {ApplyStatus{1, StatusType::Strength, 1}}, {ApplyStatus{1, StatusType::Weak, 1}}
    })));
    CHECK(registry.registerCard(fixedCard("wide", {{Damage{2, kMaxInt}}}, CardType::Attack)));
    BattleEngine wide(std::move(registry));
    start(wide, configFor(player({"setup", "wide"}), {{"wide"}}));
    play(wide, 1, "setup");
    const auto hit = play(wide, 1, "wide");
    const int expected = static_cast<int>((static_cast<std::int64_t>(kMaxInt) + 1) * 75 / 100);
    CHECK(eventsOf<DamageDealt>(hit).front().incomingDamage == expected);
    CHECK(hit.state.enemies[0].unit.hp == kMaxInt - expected);
}

void testPowerLifecycle() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("power", {
        {ApplyStatus{1, StatusType::Strength, 1}}, {DrawCards{1, 10}}
    }, CardType::Power, TargetType::Self)));
    CHECK(registry.registerCard(fixedCard("exhaust", {}, CardType::Skill, TargetType::None, 0, true)));
    CHECK(registry.registerCard(fixedCard("normal")));
    BattleEngine engine(std::move(registry));
    start(engine, configFor(player({"power", "power", "exhaust", "normal"})));
    const auto firstId = inHand(engine, 1, "power");
    const auto first = play(engine, 1, "power");
    CHECK(first.state.players[0].hand.size() == 3);
    CHECK(first.state.players[0].activePowers[0].id == firstId);
    CHECK(eventsOf<CardDrawn>(first).empty());
    CHECK(eventsOf<CardDiscarded>(first).empty() && eventsOf<CardExhausted>(first).empty());
    const auto turn = end(engine);
    CHECK(turn.state.players[0].hand.size() == 3 && turn.state.players[0].activePowers.size() == 1);
    CHECK(std::count_if(turn.state.players[0].hand.begin(), turn.state.players[0].hand.end(),
                        [](const auto& card) { return card.definitionId == "power"; }) == 1);
    const auto secondId = inHand(engine, 1, "power");
    CHECK(secondId != firstId);
    play(engine, 1, "power");
    play(engine, 1, "exhaust");
    const auto late = end(engine);
    CHECK(late.state.players[0].activePowers.size() == 2);
    CHECK(late.state.players[0].activePowers[0].id == firstId);
    CHECK(late.state.players[0].activePowers[1].id == secondId);
    CHECK(late.state.players[0].unit.strength == 2);
    CHECK(late.state.players[0].hand.size() == 1);
    CHECK(late.state.players[0].hand.front().definitionId == "normal");
    CHECK(late.state.players[0].exhaustPile.size() == 1);
    CHECK(end(engine).state.players[0].hand.size() == 1);
}

void checkEquivalent(const BattleEngine& a, const BattleEngine& b) {
    CHECK(sameState(a.getState(), b.getState()));
    CHECK(sameList(a.getLog(), b.getLog(), sameEvent));
}

void testRandomDiscard() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("prepare", {{DrawCards{1, 2}}, {DiscardRandomCards{1, 2}}})));
    CHECK(registry.registerCard(fixedCard("all", {{DiscardRandomCards{1, 100}}})));
    CHECK(registry.registerCard(fixedCard("single", {{DiscardRandomCards{1, 1}}})));
    auto config = configFor(player(std::vector<CardId>(7, "prepare")));
    config.rules = {3, 4, 6};
    config.randomSeed = 2;
    BattleEngine a(registry), b(registry);
    const auto initial = start(a, config);
    start(b, config);
    checkEquivalent(a, b);
    const auto played = inHand(a, 1, "prepare");
    const auto result = play(a, 1, "prepare");
    play(b, 1, "prepare");
    checkEquivalent(a, b);
    auto remaining = initial.state.players[0].hand;
    remaining.erase(std::find_if(remaining.begin(), remaining.end(),
                                 [&](const auto& card) { return card.id == played; }));
    for (const auto& draw : eventsOf<CardDrawn>(result)) {
        remaining.push_back(draw.card);
    }
    CHECK(remaining.size() == 5);
    const auto discarded = eventsOf<CardDiscarded>(result);
    CHECK(discarded.size() == 3 && discarded.back().card.id == played);
    CHECK(discarded[0].card.id != discarded[1].card.id);
    // Seed 2 selects both newly drawn instances, in reverse draw order.
    const auto drawn = eventsOf<CardDrawn>(result);
    CHECK(drawn.size() == 2 && drawn[0].card.id == 7 && drawn[1].card.id == 2);
    CHECK(discarded[0].card.id == 2 && discarded[1].card.id == 7);
    CHECK(eventIndex<CardDrawn>(result, 1) < eventIndex<CardDiscarded>(result));
    for (std::size_t i = 0; i < 2; ++i) {
        const auto it = std::find_if(remaining.begin(), remaining.end(),
                                     [&](const auto& card) { return sameCard(card, discarded[i].card); });
        CHECK(it != remaining.end());
        remaining.erase(it);
        CHECK(result.events[eventIndex<CardDiscarded>(result, i)].sourceCardInstanceId == played);
    }
    CHECK(sameList(remaining, result.state.players[0].hand, sameCard));
    end(a);
    end(b);
    checkEquivalent(a, b);

    // A reference implementation of the existing V1 integer sampler tracks exactly
    // the two shuffles. An intervening full-hand discard must not advance this stream.
    std::mt19937 random(123);
    auto referenceShuffle = [&](std::vector<CardInstanceId>& ids) {
        for (std::size_t n = ids.size(); n > 1; --n) {
            const auto max = std::numeric_limits<std::uint64_t>::max();
            const auto limit = max - max % n;
            std::uint64_t sample;
            do {
                sample = static_cast<std::uint64_t>(random()) << 32;
                sample |= random();
            } while (sample >= limit);
            std::swap(ids[n - 1], ids[static_cast<std::size_t>(sample % n)]);
        }
    };
    BattleEngine all(registry);
    config = configFor(player(std::vector<CardId>(6, "all")));
    config.randomSeed = 123;
    const auto allStarted = start(all, config);
    std::vector<CardInstanceId> expected{1, 2, 3, 4, 5, 6};
    referenceShuffle(expected);
    std::reverse(expected.begin(), expected.end());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(allStarted.state.players[0].hand[i].id == expected[i]);
    }
    const auto allResult = play(all, 1, "all");
    std::rotate(expected.begin(), expected.begin() + 1, expected.end());
    CHECK(allResult.state.players[0].hand.empty());
    const auto allDiscarded = eventsOf<CardDiscarded>(allResult);
    CHECK(allDiscarded.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(allDiscarded[i].card.id == expected[i]);
    }
    referenceShuffle(expected);
    std::reverse(expected.begin(), expected.end());
    const auto allNext = end(all);
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(allNext.state.players[0].hand[i].id == expected[i]);
    }

    BattleEngine empty(std::move(registry));
    start(empty, configFor(player({"single"})));
    CHECK(eventsOf<CardDiscarded>(play(empty, 1, "single")).size() == 1);
}

void testAttackCountsAndRelics() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard({"attack", "Attack", "", CardType::Attack, 0, TargetType::None, false,
        [](const BattleState& state, EntityId owner, const CardInstance& card, auto) {
            const auto& self = state.players[owner - 1];
            CHECK(self.attacksPlayedThisTurn > 0);
            CHECK(std::none_of(self.hand.begin(), self.hand.end(),
                               [&](const auto& held) { return held.id == card.id; }));
            Effects effects;
            for (const auto& enemy : state.enemies) {
                effects.push_back({Damage{enemy.unit.id, self.attacksPlayedThisTurn}});
                effects.push_back({Damage{enemy.unit.id, self.attacksPlayedThisTurn}});
            }
            return effects;
        }}));
    CHECK(registry.registerCard(fixedCard("skill")));
    CHECK(registry.registerCard(fixedCard("power", {}, CardType::Power)));
    CHECK(registry.registerRelic({"start", "", "", {RelicTrigger::BattleStarted},
        [](const BattleState& state, EntityId owner, const BattleEvent& event) {
            CHECK(std::holds_alternative<BattleStarted>(event.data));
            CHECK(state.players[owner - 1].hand.empty());
            return Effects{{GainBlock{owner, 5}}, {ApplyStatus{owner, StatusType::Metallicize, 1}}};
        }}));
    CHECK(registry.registerRelic({"opening-a", "", "", {RelicTrigger::OpeningTurn},
        [](const BattleState& state, EntityId owner, const BattleEvent& event) {
            CHECK(std::get<TurnStarted>(event.data).unitId == owner);
            CHECK(state.round == 1);
            CHECK(state.players[owner - 1].energy == 3);
            CHECK(state.players[owner - 1].unit.block == 0);
            CHECK(state.players[owner - 1].hand.empty());
            return Effects{{DrawCards{owner, 2}}, {GainEnergy{owner, 1}}};
        }}));
    CHECK(registry.registerRelic({"opening-b", "", "", {RelicTrigger::OpeningTurn},
        [](const BattleState& state, EntityId owner, const BattleEvent&) {
            CHECK(state.players[owner - 1].hand.size() == 2);
            CHECK(state.players[owner - 1].energy == 4);
            return Effects{{GainBlock{owner, 4}}};
        }}));
    CHECK(registry.registerRelic({"combo", "", "", {RelicTrigger::CardPlayed},
        [](const BattleState& state, EntityId owner, const BattleEvent& event) {
            const auto& played = std::get<CardPlayed>(event.data);
            CHECK(played.playerId == owner);
            const auto& self = state.players[owner - 1];
            if (played.card.definitionId != "attack") {
                return Effects{};
            }
            CHECK(sameCard(self.discardPile.back(), played.card));
            if (self.attacksPlayedThisTurn != 3) {
                return Effects{};
            }
            return Effects{{GainBlock{owner, 4}}};
        }}));
    CHECK(registry.registerRelic({"end", "", "", {RelicTrigger::TurnEnded},
        [](const BattleState& state, EntityId owner, const BattleEvent& event) {
            CHECK(std::get<TurnEnded>(event.data).unitId == owner);
            CHECK(state.players[owner - 1].turnEnded);
            CHECK(state.players[owner - 1].attacksPlayedThisTurn == 3);
            return Effects{{DrawCards{owner, 1}}, {GainBlock{owner, 2}}};
        }}));

    const std::vector<RelicId> relics{"opening-a", "start", "combo", "opening-b", "end"};
    const std::vector<CardId> deck{"attack", "attack", "attack", "skill", "power"};
    auto config = configFor(player(deck, relics), {{"idle"}, {"idle"}});
    config.players.push_back(player(deck, relics));
    config.rules = {3, 3, 5};
    BattleEngine engine(std::move(registry));
    const auto began = start(engine, config);
    const auto triggers = eventsOf<RelicTriggered>(began);
    CHECK(triggers.size() == 6);
    CHECK(triggers[0].ownerId == 1 && triggers[0].relicId == "start");
    CHECK(triggers[1].ownerId == 2 && triggers[1].relicId == "start");
    CHECK(triggers[2].ownerId == 1 && triggers[2].relicId == "opening-a");
    CHECK(triggers[3].ownerId == 1 && triggers[3].relicId == "opening-b");
    CHECK(triggers[4].ownerId == 2 && triggers[4].relicId == "opening-a");
    CHECK(triggers[5].ownerId == 2 && triggers[5].relicId == "opening-b");
    for (const auto& trigger : triggers) {
        const auto& original = engine.getLog().at(trigger.triggerSequence - 1);
        if (trigger.relicId == "start") {
            CHECK(std::holds_alternative<BattleStarted>(original.data));
        } else {
            CHECK(std::get<TurnStarted>(original.data).unitId == trigger.ownerId);
        }
    }
    CHECK(began.state.players[0].hand.size() == 5 && began.state.players[1].hand.size() == 5);

    const auto first = play(engine, 1, "attack");
    CHECK(eventsOf<DamageDealt>(first).size() == 4);
    CHECK(first.state.players[0].attacksPlayedThisTurn == 1);
    CHECK(first.state.players[1].attacksPlayedThisTurn == 0);
    play(engine, 2, "attack");
    play(engine, 1, "attack");
    play(engine, 1, "skill");
    play(engine, 1, "power");
    const auto combo1 = play(engine, 1, "attack");
    CHECK(combo1.state.players[0].attacksPlayedThisTurn == 3);
    CHECK(combo1.state.players[1].attacksPlayedThisTurn == 1);
    CHECK(combo1.state.players[0].unit.block == 8);
    CHECK(eventsOf<RelicTriggered>(combo1).size() == 1);
    CHECK(eventsOf<RelicTriggered>(combo1)[0].triggerSequence ==
          combo1.events[eventIndex<CardPlayed>(combo1)].sequence);
    const auto ended1 = end(engine, 1);
    CHECK(ended1.state.players[0].attacksPlayedThisTurn == 3);
    CHECK(ended1.state.players[0].hand.size() == 1);
    CHECK(ended1.state.players[0].unit.block == 11);
    CHECK(eventIndex<TurnEnded>(ended1) < eventIndex<RelicTriggered>(ended1));
    CHECK(eventIndex<RelicTriggered>(ended1) < eventIndex<BlockGained>(ended1));
    CHECK(eventsOf<BlockGained>(ended1)[0].amount == 2);
    CHECK(eventsOf<BlockGained>(ended1)[1].amount == 1);
    reject(engine, {1, EndTurn{}}, BattleError::TurnAlreadyEnded);
    play(engine, 2, "attack");
    const auto combo2 = play(engine, 2, "attack");
    CHECK(combo2.state.players[1].attacksPlayedThisTurn == 3);
    CHECK(eventsOf<RelicTriggered>(combo2)[0].ownerId == 2);
    const auto round2 = end(engine, 2);
    CHECK(round2.state.players[0].attacksPlayedThisTurn == 0);
    CHECK(round2.state.players[1].attacksPlayedThisTurn == 0);
    CHECK(!round2.state.players[0].turnEnded && !round2.state.players[1].turnEnded);
    const auto resets = eventsOf<AttackCountChanged>(round2);
    CHECK(resets.size() == 2 && resets[0].playerId == 1 && resets[1].playerId == 2);
    CHECK(eventIndex<AttackCountChanged>(round2, 1) < eventIndex<TurnStarted>(round2, 2));
    CHECK(eventsOf<RelicTriggered>(round2).size() == 1); // only player 2's end relic
    CHECK(eventsOf<RelicTriggered>(round2)[0].relicId == "end");
    CHECK(round2.state.players[0].energy == 3 && round2.state.players[1].energy == 3);
}

void testPhaseTransitions() {
    auto registry = baseRegistry();
    auto enemy = idleEnemy("phased", 20);
    enemy.generateIntent = [](const BattleState&, const EnemyState& self) {
        return EnemyIntent{"phase-" + std::to_string(self.phaseIndex), EnemyIntentType::Other,
                           {}, std::nullopt, {999}};
    };
    enemy.checkPhaseTransition = [](const BattleState&, const EnemyState& self, int previous)
        -> std::optional<EnemyPhaseTransition> {
        CHECK(previous > self.unit.hp && self.unit.hp > 0);
        if (self.phaseIndex == 0 && previous > 10 && self.unit.hp <= 10) {
            return EnemyPhaseTransition{1, {{GainBlock{self.unit.id, 5}},
                                             {LoseHp{self.unit.id, 1}}}};
        }
        if (self.phaseIndex == 1) {
            return EnemyPhaseTransition{2, {{GainBlock{self.unit.id, 1}}}};
        }
        return std::nullopt;
    };
    CHECK(registry.registerEnemy(enemy));
    CHECK(registry.registerCard(fixedCard("multi-hit", {
        {GainBlock{2, 3}}, {Damage{2, 3}}, {Damage{2, 4}}, {Damage{2, 5}}, {Damage{2, 2}}
    }, CardType::Attack)));
    CHECK(registry.registerCard(fixedCard("kill", {{Damage{2, 100}}}, CardType::Attack)));
    auto config = configFor(player({"multi-hit", "kill"}), {{"phased", 14}, {"phased", 11}});
    BattleEngine engine(registry);
    const auto initial = start(engine, config);
    CHECK(initial.state.enemies[0].intent->estimatedDamageByTarget.empty());
    const auto multi = play(engine, 1, "multi-hit");
    CHECK(multi.state.enemies[0].unit.hp == 7 && multi.state.enemies[0].unit.block == 1);
    CHECK(multi.state.enemies[0].phaseIndex == 2);
    CHECK(multi.state.enemies[1].phaseIndex == 0 && multi.state.enemies[1].unit.hp == 11);
    CHECK(multi.state.enemies[0].actionHistory.empty());
    CHECK(multi.state.enemies[0].intent->actionId == "phase-2");
    const auto phases = eventsOf<EnemyPhaseChanged>(multi);
    CHECK(phases.size() == 2);
    CHECK(phases[0].previousPhase == 0 && phases[0].currentPhase == 1);
    CHECK(phases[1].previousPhase == 1 && phases[1].currentPhase == 2);
    CHECK(eventIndex<DamageDealt>(multi, 1) < eventIndex<EnemyPhaseChanged>(multi));
    CHECK(eventIndex<EnemyPhaseChanged>(multi) < eventIndex<BlockGained>(multi, 1));
    CHECK(eventIndex<BlockGained>(multi, 1) < eventIndex<DamageDealt>(multi, 2));
    CHECK(eventIndex<DamageDealt>(multi, 3) < eventIndex<EnemyPhaseChanged>(multi, 1));
    CHECK(eventsOf<DamageDealt>(multi)[2].blockAbsorbed == 5);
    const auto phaseEvent = multi.events[eventIndex<EnemyPhaseChanged>(multi)];
    CHECK(phaseEvent.sourceId == 2 && !phaseEvent.sourceCardInstanceId);
    CHECK(multi.events[eventIndex<BlockGained>(multi, 1)].sourceId == 2);
    const auto killed = play(engine, 1, "kill");
    CHECK(killed.state.enemies[0].unit.hp == 0 && !killed.state.enemies[0].intent);
    CHECK(eventsOf<EnemyPhaseChanged>(killed).empty());

    CHECK(registry.registerCard(fixedCard("direct", {{LoseHp{2, 1}}})));
    BattleEngine direct(std::move(registry));
    start(direct, configFor(player({"direct"}), {{"phased", 11}}));
    const auto lost = play(direct, 1, "direct");
    CHECK(lost.state.enemies[0].unit.hp == 9);
    CHECK(lost.state.enemies[0].phaseIndex == 1);
    CHECK(eventsOf<HpLost>(lost).size() == 2); // direct HP loss and non-recursive transition effect
    CHECK(eventsOf<EnemyPhaseChanged>(lost).size() == 1);
}

void testPoisonPhaseAndIntentRefresh() {
    auto registry = baseRegistry();
    auto enemy = attackingEnemy("poison-phase", 20, 3);
    enemy.generateIntent = [](const BattleState&, const EnemyState& self) {
        return EnemyIntent{"attack", EnemyIntentType::Attack, {1},
                           self.phaseIndex == 0 ? 3 : 7};
    };
    enemy.checkPhaseTransition = [](const BattleState&, const EnemyState& self, int previous)
        -> std::optional<EnemyPhaseTransition> {
        if (previous > 10 && self.unit.hp <= 10) {
            CHECK(self.unit.poison == 1); // the complete poison tick precedes the transition
            return EnemyPhaseTransition{1, {{GainBlock{self.unit.id, 5}}}};
        }
        return std::nullopt;
    };
    CHECK(registry.registerEnemy(enemy));
    CHECK(registry.registerCard(fixedCard("poison", {{ApplyPoison{2, 2}}, {GainBlock{2, 9}}})));
    BattleEngine engine(std::move(registry));
    start(engine, configFor(player({"poison"}), {{"poison-phase", 11}}));
    const auto poison = play(engine, 1, "poison");
    CHECK(poison.state.enemies[0].intent->amount == 3);
    const auto turn = end(engine);
    CHECK(turn.state.enemies[0].phaseIndex == 1 && turn.state.enemies[0].unit.hp == 9);
    CHECK(turn.state.enemies[0].unit.block == 5);
    CHECK(turn.state.players[0].unit.hp == 93);
    CHECK(eventIndex<BlockLost>(turn) < eventIndex<HpLost>(turn));
    CHECK(eventIndex<HpLost>(turn) < eventIndex<PoisonChanged>(turn));
    CHECK(eventIndex<PoisonChanged>(turn) < eventIndex<EnemyPhaseChanged>(turn));
    CHECK(eventIndex<EnemyPhaseChanged>(turn) < eventIndex<EnemyIntentChanged>(turn));
    CHECK(eventIndex<EnemyIntentChanged>(turn) < eventIndex<EnemyAction>(turn));
    CHECK(eventsOf<EnemyAction>(turn)[0].intent.estimatedDamageByTarget == std::vector<int>{7});
    CHECK(eventsOf<DamageDealt>(turn)[0].incomingDamage == 7);
    CHECK(turn.state.enemies[0].actionHistory.size() == 1);
}

void testVictoryAndDefeat() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("kill", {{Damage{3, 100}}}, CardType::Attack)));
    CHECK(registry.registerCard(fixedCard("mutual", {{LoseHp{1, 100}}, {LoseHp{2, 100}}})));
    CHECK(registry.registerCard(fixedCard("power-kill", {{LoseHp{2, 100}}}, CardType::Power)));
    CHECK(registry.registerRelic({"heal-a", "", "", {RelicTrigger::Victory},
        [](const BattleState& state, EntityId owner, const BattleEvent& event) {
            CHECK(state.outcome == BattleOutcome::Victory && state.phase != BattlePhase::Finished);
            CHECK(std::holds_alternative<VictoryDecided>(event.data));
            CHECK(std::all_of(state.enemies.begin(), state.enemies.end(),
                              [](const auto& enemy) { return !enemy.intent; }));
            return Effects{{Heal{owner, 3}}};
        }}));
    CHECK(registry.registerRelic({"heal-b", "", "", {RelicTrigger::Victory},
        [](const BattleState& state, EntityId owner, const BattleEvent&) {
            CHECK(state.players[owner - 1].unit.hp == (owner == 1 ? 13 : 8));
            return Effects{{Heal{owner, 10}}};
        }}));
    CHECK(registry.registerRelic(fixedRelic("skip-on-kill", RelicTrigger::CardPlayed,
                                            {{LoseHp{1, 100}}})));
    const std::vector<RelicId> relics{"heal-a", "skip-on-kill", "heal-b"};
    auto config = configFor(player({"kill"}, relics));
    config.players[0].maxHp = 20;
    config.players[0].initialHp = 10;
    config.players.push_back(player({}, relics));
    config.players[1].maxHp = 20;
    config.players[1].initialHp = 5;
    BattleEngine engine(registry);
    start(engine, config);
    const auto won = play(engine, 1, "kill");
    CHECK(won.state.outcome == BattleOutcome::Victory);
    CHECK(won.state.players[0].unit.hp == 20 && won.state.players[1].unit.hp == 18);
    CHECK(won.state.players[0].attacksPlayedThisTurn == 1);
    CHECK(eventsOf<VictoryDecided>(won).size() == 1 && eventsOf<BattleEnded>(won).size() == 1);
    CHECK(eventIndex<CardDiscarded>(won) < eventIndex<VictoryDecided>(won));
    const auto triggered = eventsOf<RelicTriggered>(won);
    CHECK(triggered.size() == 4);
    CHECK(triggered[0].ownerId == 1 && triggered[0].relicId == "heal-a");
    CHECK(triggered[1].ownerId == 1 && triggered[1].relicId == "heal-b");
    CHECK(triggered[2].ownerId == 2 && triggered[2].relicId == "heal-a");
    CHECK(triggered[3].ownerId == 2 && triggered[3].relicId == "heal-b");
    for (const auto& relic : triggered) {
        CHECK(relic.triggerSequence == won.events[eventIndex<VictoryDecided>(won)].sequence);
    }
    CHECK(eventIndex<HpHealed>(won, 3) + 1 == eventIndex<BattleEnded>(won));
    CHECK(eventsOf<HpHealed>(won)[1].amount == 7);
    reject(engine, {2, EndTurn{}}, BattleError::BattleAlreadyFinished);

    BattleEngine mutual(registry);
    start(mutual, configFor(player({"mutual"}, {"heal-a"})));
    const auto lost = play(mutual, 1, "mutual");
    CHECK(lost.state.outcome == BattleOutcome::Defeat);
    CHECK(lost.state.enemies[0].unit.hp == 0 && lost.state.players[0].unit.hp == 0);
    CHECK(eventsOf<VictoryDecided>(lost).empty() && eventsOf<RelicTriggered>(lost).empty());
    CHECK(eventIndex<CardDiscarded>(lost) < eventIndex<BattleEnded>(lost));

    BattleEngine power(std::move(registry));
    config = configFor(player({"power-kill"}, {"heal-a"}));
    config.players[0].initialHp = 10;
    start(power, config);
    const auto lethalPower = play(power, 1, "power-kill");
    CHECK(lethalPower.state.players[0].activePowers.size() == 1);
    CHECK(eventIndex<PowerActivated>(lethalPower) < eventIndex<VictoryDecided>(lethalPower));
    CHECK(lethalPower.state.players[0].unit.hp == 13);
}

void testAutomaticVictory() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("poison-kill", {{ApplyPoison{2, 100}}})));
    CHECK(registry.registerRelic(fixedRelic("heal", RelicTrigger::Victory, {{Heal{1, 8}}})));
    CHECK(registry.registerRelic(fixedRelic("kill-start", RelicTrigger::BattleStarted, {{LoseHp{2, 100}}})));
    CHECK(registry.registerRelic(fixedRelic("kill-opening", RelicTrigger::OpeningTurn, {{LoseHp{2, 100}}})));
    CHECK(registry.registerRelic(fixedRelic("invalid-start", RelicTrigger::BattleStarted, {{Damage{0, 1}}})));
    CHECK(registry.registerRelic(fixedRelic("invalid-opening", RelicTrigger::OpeningTurn, {{Damage{0, 1}}})));
    BattleEngine poisoned(registry);
    auto config = configFor(player({"poison-kill"}, {"heal"}));
    config.players[0].initialHp = 10;
    start(poisoned, config);
    play(poisoned, 1, "poison-kill");
    const auto win = end(poisoned);
    CHECK(win.state.outcome == BattleOutcome::Victory && win.state.round == 1);
    CHECK(win.state.players[0].unit.hp == 18);
    CHECK(eventsOf<EnemyAction>(win).empty());
    CHECK(eventIndex<HpLost>(win) < eventIndex<VictoryDecided>(win));
    CHECK(eventIndex<VictoryDecided>(win) < eventIndex<HpHealed>(win));
    CHECK(eventIndex<HpHealed>(win) < eventIndex<BattleEnded>(win));

    BattleEngine atStart(registry);
    config.players[0].relics = {"kill-start", "invalid-start", "heal"};
    const auto startWin = start(atStart, config);
    CHECK(startWin.state.outcome == BattleOutcome::Victory && startWin.state.revision == 1);
    CHECK(startWin.state.players[0].unit.hp == 18);
    CHECK(eventsOf<TurnStarted>(startWin).empty() && eventsOf<CardDrawn>(startWin).empty());
    CHECK(eventsOf<RelicTriggered>(startWin).size() == 2);

    BattleEngine atOpening(std::move(registry));
    config.players[0].relics = {"kill-opening", "invalid-opening", "heal"};
    const auto openingWin = start(atOpening, config);
    CHECK(openingWin.state.outcome == BattleOutcome::Victory && openingWin.state.revision == 1);
    CHECK(openingWin.state.players[0].unit.hp == 18);
    CHECK(eventsOf<TurnStarted>(openingWin).size() == 1 && eventsOf<CardDrawn>(openingWin).empty());
    CHECK(eventsOf<RelicTriggered>(openingWin).size() == 2);
    CHECK(eventIndex<TurnStarted>(openingWin) < eventIndex<RelicTriggered>(openingWin));
}

void testInvalidEffectsAndOverflow() {
    const std::vector<Effects> invalid{
        {{Damage{0, 1}}},
        {{Damage{2, -1}}},
        {{Damage{2, 0}, 999}},
        {{GainBlock{1, -1}}},
        {{DrawCards{2, 0}}},
        {{GainEnergy{2, 1}}},
        {{DiscardRandomCards{2, 0}}},
        {{DiscardRandomCards{1, -1}}},
        {{ApplyStatus{1, static_cast<StatusType>(99), 0}}},
        {{ApplyStatus{2, StatusType::NoxiousFumes, 0}}},
        {{ApplyStatus{1, StatusType::Weak, -1}}},
        {{ApplyStatus{1, StatusType::Strength, kMaxInt}}, {ApplyStatus{1, StatusType::Strength, 1}}},
        {{ApplyStatus{1, StatusType::Dexterity, kMaxInt}}, {GainBlock{1, 1}}},
        {{GainBlock{1, kMaxInt}}},
        {{GainEnergy{1, kMaxInt}}},
        {{ApplyPoison{2, kMaxInt}}, {ApplyPoison{2, 1}}},
        {{RemovePoison{2, -1}}},
        {{Heal{1, -1}}},
        {{LoseHp{2, -1}}}
    };
    for (const auto& effects : invalid) {
        auto registry = baseRegistry();
        Effects prefix{{GainBlock{1, 1}}};
        prefix.insert(prefix.end(), effects.begin(), effects.end());
        CHECK(registry.registerCard(fixedCard("invalid", prefix, CardType::Attack)));
        BattleEngine engine(std::move(registry));
        start(engine, configFor(player({"invalid"})));
        reject(engine, {1, PlayCard{inHand(engine, 1, "invalid"), std::nullopt}},
               BattleError::InvalidContent);
    }

    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("overflow", {
        {ApplyStatus{1, StatusType::Strength, kMaxInt}}, {Damage{2, 1}}
    }, CardType::Attack)));
    CHECK(registry.registerCard({"throw", "", "", CardType::Skill, 0, TargetType::None, false,
        [](const BattleState&, EntityId, const CardInstance&, auto) -> Effects {
            throw std::runtime_error("card callback failed");
        }}));
    BattleEngine damage(registry);
    start(damage, configFor(player({"overflow", "throw"})));
    reject(damage, {1, PlayCard{inHand(damage, 1, "overflow"), std::nullopt}},
           BattleError::InvalidContent);
    reject(damage, {1, PlayCard{inHand(damage, 1, "throw"), std::nullopt}},
           BattleError::InvalidContent);

    CHECK(registry.registerEnemy(attackingEnemy("huge", 100, kMaxInt)));
    CHECK(registry.registerCard(fixedCard("vulnerable", {{ApplyStatus{1, StatusType::Vulnerable, 1}}})));
    BattleEngine preview(registry);
    start(preview, configFor(player({"vulnerable"}), {{"huge"}}));
    reject(preview, {1, PlayCard{inHand(preview, 1, "vulnerable"), std::nullopt}},
           BattleError::InvalidContent);

    CHECK(registry.registerCard(fixedCard("metal-overflow", {
        {ApplyStatus{1, StatusType::Metallicize, kMaxInt}}, {GainBlock{1, 1}}
    })));
    BattleEngine endOverflow(std::move(registry));
    start(endOverflow, configFor(player({"metal-overflow"})));
    play(endOverflow, 1, "metal-overflow");
    reject(endOverflow, {1, EndTurn{}}, BattleError::InvalidContent);
}

void testRandomRollbackAndStartRetry() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("bad", {{DiscardRandomCards{1, 2}}, {Damage{999, 1}}},
                                          CardType::Attack)));
    CHECK(registry.registerCard(fixedCard("good", {{DiscardRandomCards{1, 2}}})));
    CHECK(registry.registerCard(fixedCard("filler")));
    CHECK(registry.registerRelic(fixedRelic("bad-start", RelicTrigger::BattleStarted,
                                           {{DrawCards{1, 4}}, {DiscardRandomCards{1, 1}},
                                            {ApplyStatus{2, StatusType::NoxiousFumes, 1}}})));
    auto config = configFor(player({"bad", "good", "filler", "filler", "filler"}));
    config.randomSeed = 818;
    BattleEngine failed(registry), fresh(registry);
    auto badConfig = config;
    badConfig.players[0].relics = {"bad-start"};
    expectFailure(failed, BattleError::InvalidContent, [&] { return failed.startBattle(badConfig); });
    CHECK(failed.getState().phase == BattlePhase::NotStarted && failed.getLog().empty());
    start(failed, config);
    start(fresh, config);
    checkEquivalent(failed, fresh);
    reject(failed, {1, PlayCard{inHand(failed, 1, "bad"), std::nullopt}}, BattleError::InvalidContent);
    checkEquivalent(failed, fresh);
    play(failed, 1, "good");
    play(fresh, 1, "good");
    checkEquivalent(failed, fresh);
    end(failed);
    end(fresh);
    checkEquivalent(failed, fresh);
}

void testInvalidTransitionsAndEnemyActions() {
    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("hit", {{Damage{2, 3}}}, CardType::Attack)));
    auto invalidPhase = idleEnemy("invalid-phase");
    invalidPhase.checkPhaseTransition = [](const BattleState&, const EnemyState&, int) {
        return std::optional<EnemyPhaseTransition>{{0, {}}};
    };
    CHECK(registry.registerEnemy(invalidPhase));
    invalidPhase.id = "invalid-phase-effect";
    invalidPhase.checkPhaseTransition = [](const BattleState&, const EnemyState& enemy, int) {
        return std::optional<EnemyPhaseTransition>{{1, {{GainBlock{enemy.unit.id, 1}}, {Heal{999, 1}}}}};
    };
    CHECK(registry.registerEnemy(invalidPhase));
    for (const auto& id : {"invalid-phase", "invalid-phase-effect"}) {
        BattleEngine engine(registry);
        start(engine, configFor(player({"hit"}), {{id}}));
        reject(engine, {1, PlayCard{inHand(engine, 1, "hit"), std::nullopt}},
               BattleError::InvalidContent);
    }
    auto invalidAction = attackingEnemy("bad-action", 100, 5);
    invalidAction.generateEffects = [](const BattleState&, const EnemyState&, const EnemyIntent&) {
        return Effects{{Damage{1, 6}}}; // base damage conflicts with the intent
    };
    CHECK(registry.registerEnemy(invalidAction));
    invalidAction.id = "bad-target";
    invalidAction.generateEffects = [](const BattleState&, const EnemyState&, const EnemyIntent&) {
        return Effects{{Damage{2, 5}}}; // target not advertised by the intent
    };
    CHECK(registry.registerEnemy(invalidAction));
    auto invalidIntent = idleEnemy("bad-intent");
    invalidIntent.generateIntent = [](const BattleState&, const EnemyState&) {
        return EnemyIntent{"bad", EnemyIntentType::Attack, {999}, 5};
    };
    CHECK(registry.registerEnemy(invalidIntent));
    for (const auto& id : {"bad-action", "bad-target"}) {
        BattleEngine engine(registry);
        start(engine, configFor(player({"hit"}), {{id}}));
        reject(engine, {1, EndTurn{}}, BattleError::InvalidContent);
    }
    BattleEngine bad(std::move(registry));
    auto config = configFor(player({"hit"}), {{"bad-intent"}});
    expectFailure(bad, BattleError::InvalidContent, [&] { return bad.startBattle(config); });
}

void testVictoryRollbackAndDeadOwners() {
    const std::vector<Effects> invalid{
        {{Damage{1, 0}}},
        {{Heal{2, 1}}}, // enemy, even when dead
        {{Heal{99, 0}}},
        {{Heal{1, -1}}},
        {{Heal{1, 1}, 99}},
        {{ApplyStatus{1, StatusType::Strength, 1}}}
    };
    for (const auto& effects : invalid) {
        auto registry = baseRegistry();
        CHECK(registry.registerCard(fixedCard("kill", {{DiscardRandomCards{1, 1}}, {Damage{2, 100}}},
                                              CardType::Attack)));
        CHECK(registry.registerCard(fixedCard("filler")));
        CHECK(registry.registerRelic(fixedRelic("good", RelicTrigger::Victory, {{Heal{1, 5}}})));
        CHECK(registry.registerRelic(fixedRelic("bad", RelicTrigger::Victory, effects)));
        auto config = configFor(player({"kill", "filler", "filler"}, {"good", "bad"}));
        config.players[0].initialHp = 50;
        BattleEngine engine(std::move(registry));
        start(engine, config);
        reject(engine, {1, PlayCard{inHand(engine, 1, "kill"), std::nullopt}},
               BattleError::InvalidContent);
    }

    auto registry = baseRegistry();
    CHECK(registry.registerCard(fixedCard("kill", {{LoseHp{2, 100}}, {LoseHp{3, 100}}})));
    CHECK(registry.registerRelic(fixedRelic("heal-dead", RelicTrigger::Victory, {{Heal{2, 0}}})));
    CHECK(registry.registerRelic(fixedRelic("heal-living", RelicTrigger::Victory, {{Heal{1, 8}}})));
    auto config = configFor(player({"kill"}, {"heal-dead"}));
    config.players[0].initialHp = 10;
    config.players.push_back(player({}, {"heal-dead"}));
    BattleEngine illegal(registry);
    start(illegal, config);
    reject(illegal, {1, PlayCard{inHand(illegal, 1, "kill"), std::nullopt}},
           BattleError::InvalidContent);

    config.players[0].relics = {"heal-living"};
    BattleEngine legal(std::move(registry));
    start(legal, config);
    const auto win = play(legal, 1, "kill");
    CHECK(win.state.players[0].unit.hp == 18 && win.state.players[1].unit.hp == 0);
    CHECK(eventsOf<RelicTriggered>(win).size() == 1);
    CHECK(eventsOf<RelicTriggered>(win)[0].ownerId == 1);
}

void testEnemyRetargetAndTurnProgression() {
    auto registry = baseRegistry();
    auto enemy = attackingEnemy("first-living", 100, 5);
    enemy.generateIntent = [](const BattleState& state, const EnemyState&) {
        for (const auto& player : state.players) {
            if (player.unit.hp > 0) {
                return EnemyIntent{"hit", EnemyIntentType::Attack, {player.unit.id}, 5};
            }
        }
        return EnemyIntent{"idle", EnemyIntentType::Other, {}};
    };
    CHECK(registry.registerEnemy(enemy));
    auto config = configFor(player(), {{"first-living"}, {"first-living"}});
    config.players.push_back(player());
    config.players[0].initialHp = 1;
    BattleEngine engine(registry);
    start(engine, config);
    end(engine, 1);
    const auto next = end(engine, 2);
    CHECK(next.state.players[0].unit.hp == 0 && next.state.players[1].unit.hp == 95);
    CHECK(next.state.round == 2);
    const auto actions = eventsOf<EnemyAction>(next);
    CHECK(actions.size() == 2);
    CHECK(actions[0].intent.targetIds == std::vector<EntityId>{1});
    CHECK(actions[1].intent.targetIds == std::vector<EntityId>{2});
    CHECK(eventIndex<EnemyAction>(next) < eventIndex<UnitDied>(next));
    CHECK(eventIndex<UnitDied>(next) < eventIndex<EnemyAction>(next, 1));
    reject(engine, {1, EndTurn{}}, BattleError::PlayerDead);
    CHECK(end(engine, 2).state.round == 3);

    // The enemy phase begins when the last unfinished player dies during a card's effects.
    CHECK(registry.registerCard(fixedCard("self-loss", {{LoseHp{2, 100}}})));
    config = configFor(player());
    config.players.push_back(player({"self-loss"}));
    BattleEngine selfLoss(std::move(registry));
    start(selfLoss, config);
    end(selfLoss, 1);
    const auto advanced = play(selfLoss, 2, "self-loss");
    CHECK(advanced.state.round == 2 && advanced.state.players[1].unit.hp == 0);
    CHECK(advanced.state.outcome == BattleOutcome::Undecided);
}

void testRealContent() {
    auto data = std::make_shared<content::GameplayData>();
    auto registry = content::makeContentRegistry(data);
    CHECK(data->characters().size() == 2);
    CHECK(data->cards().size() == 25);
    CHECK(data->relics().size() == 9);
    CHECK(data->enemies().size() == 8);
    auto makePlayer = [&](const std::string& id, std::vector<CardId> deck,
                          std::vector<RelicId> additionalRelics = {}) {
        const auto& hero = *data->findCharacter(id);
        PlayerSetup setup;
        setup.characterId = hero.id;
        setup.maxHp = hero.maxHp;
        setup.deck = std::move(deck);
        setup.relics = {hero.starterRelic};
        setup.relics.insert(setup.relics.end(), additionalRelics.begin(), additionalRelics.end());
        return setup;
    };
    for (const auto& hero : data->characters()) {
        const auto registered = registry.findCharacter(hero.id);
        CHECK(registered.has_value());
        const auto& definition = registered->get();
        CHECK(definition.startingDeck == hero.startingDeck());
        CHECK(definition.startingRelics == std::vector<RelicId>{hero.starterRelic});
        CHECK(definition.maxHp == hero.maxHp);
    }
    for (const auto& relic : data->relics()) {
        CHECK(registry.findRelic(relic.id).has_value());
    }
    for (const auto& enemy : data->enemies()) {
        const auto registered = registry.findEnemy(enemy->id());
        CHECK(registered.has_value() && registered->get().maxHp == enemy->maxHp());
    }
    // Execute each ordinary and upgraded card through the real adapter, including
    // every Power, exhaust, multi-hit and random-discard definition.
    for (const auto& card : data->cards()) {
        for (const auto& id : {card.id, card.id + "+"}) {
            const auto* spec = data->findCard(id);
            CHECK(spec != nullptr);
            const auto definition = registry.findCard(id);
            CHECK(definition.has_value());
            CHECK(definition->get().cost == spec->cost);
            const std::string owner = spec->characterId.empty() ? content::kIronclad : spec->characterId;
            auto config = configFor(makePlayer(owner, {id}), {{"guardian"}});
            BattleEngine engine(registry);
            start(engine, config);
            const auto result = play(engine, 1, id, spec->target == content::CardSpec::Target::OneEnemy
                                                    ? std::optional<EntityId>{2} : std::nullopt);
            const auto& self = result.state.players[0];
            if (spec->kind == content::CardSpec::Kind::Power) {
                CHECK(self.activePowers.size() == 1 && self.activePowers[0].definitionId == id);
                CHECK(definition->get().type == CardType::Power);
            } else if (spec->exhaust) {
                CHECK(self.exhaustPile.size() == 1);
            } else {
                CHECK(self.discardPile.size() == 1);
            }
            CHECK(self.attacksPlayedThisTurn == (spec->kind == content::CardSpec::Kind::Attack ? 1 : 0));
        }
    }
    // Both actual starting decks and every enemy configuration can initialize
    // and complete a player/enemy round through the same engine.
    for (const auto& hero : data->characters()) {
        for (const auto& enemy : data->enemies()) {
            BattleEngine engine(registry);
            auto config = configFor(makePlayer(hero.id, hero.startingDeck()), {{enemy->id()}});
            config.rules = {3, 5, 10};
            const auto began = start(engine, config);
            const auto expected = hero.id == content::kSilent ? 7U : 5U;
            CHECK(began.state.players[0].hand.size() == expected);
            const auto next = end(engine);
            CHECK(next.state.round == 2 && next.state.players[0].unit.hp > 0);
            CHECK(next.state.players[0].hand.size() == 5);
        }
    }

    auto config = configFor(makePlayer(content::kIronclad,
        {"inflame", "metallicize", "barricade", "iron_wave", "twin_strike", "strike+"},
        {"anchor", "lantern", "vajra", "kunai", "ornamental_fan", "shuriken", "orichalcum"}),
        {{"guardian", 65}});
    config.players[0].initialHp = 70;
    config.rules = {20, 6, 10};
    BattleEngine boss(registry);
    const auto initial = start(boss, config);
    CHECK(initial.state.players[0].unit.strength == 1);
    CHECK(initial.state.players[0].unit.block == 10);
    CHECK(initial.state.players[0].energy == 21);
    play(boss, 1, "inflame");
    play(boss, 1, "metallicize");
    play(boss, 1, "barricade");
    const auto first = play(boss, 1, "iron_wave", 2);
    CHECK(first.state.enemies[0].phaseIndex == 1);
    CHECK(first.state.enemies[0].unit.hp == 57 && first.state.enemies[0].unit.block == 6);
    CHECK(first.state.enemies[0].intent->amount == 12);
    const auto second = play(boss, 1, "twin_strike", 2);
    CHECK(second.state.enemies[0].unit.hp == 47);
    CHECK(second.state.enemies[0].unit.block == 0);
    CHECK(eventsOf<DamageDealt>(second)[0].blockAbsorbed == 6);
    const auto third = play(boss, 1, "strike+", 2);
    CHECK(third.state.players[0].attacksPlayedThisTurn == 3);
    CHECK(third.state.players[0].unit.strength == 4 && third.state.players[0].unit.dexterity == 1);
    CHECK(third.state.players[0].unit.block == 19);
    CHECK(eventsOf<RelicTriggered>(third).size() == 3);
    const auto round2 = end(boss);
    CHECK(round2.state.players[0].unit.hp == 70 && round2.state.players[0].unit.block == 10);
    CHECK(round2.state.players[0].activePowers.size() == 3);
    CHECK(round2.state.enemies[0].actionHistory == std::vector<std::string>{"enraged"});

    config = configFor(makePlayer(content::kIronclad, {"strike+"}), {{"jaw_worm", 9}});
    config.players[0].initialHp = 50;
    BattleEngine victory(registry);
    start(victory, config);
    const auto won = play(victory, 1, "strike+", 2);
    CHECK(won.state.outcome == BattleOutcome::Victory && won.state.players[0].unit.hp == 56);
    CHECK(eventIndex<VictoryDecided>(won) < eventIndex<RelicTriggered>(won));
    CHECK(eventsOf<RelicTriggered>(won)[0].relicId == content::kBurningBlood);

    config = configFor(makePlayer(content::kIronclad, {"strike", "defend"}), {{"jaw_worm"}, {"fungi_beast"}});
    config.players.push_back(makePlayer(content::kSilent,
        {"footwork+", "noxious_fumes", "deadly_poison", "catalyst+", "neutralize", "survivor", "prepared+"}));
    config.rules = {10, 5, 10};
    BattleEngine coop(std::move(registry));
    const auto dual = start(coop, config);
    CHECK(dual.state.players[1].hand.size() == 7);
    play(coop, 2, "footwork+");
    play(coop, 2, "noxious_fumes");
    play(coop, 2, "deadly_poison", 3);
    const auto catalyst = play(coop, 2, "catalyst+", 3);
    CHECK(catalyst.state.enemies[0].unit.poison == 15);
    play(coop, 2, "neutralize", 4);
    const auto survivor = play(coop, 2, "survivor");
    CHECK(survivor.state.players[1].unit.block == 11); // 8 base + 3 dexterity
    CHECK(survivor.state.players[1].hand.empty());
    CHECK(eventsOf<CardDiscarded>(survivor).size() == 2);
    play(coop, 1, "strike", 3);
    play(coop, 1, "defend");
    end(coop, 1);
    const auto coopRound = end(coop, 2);
    CHECK(coopRound.state.round == 2);
    CHECK(coopRound.state.enemies[0].unit.poison == 16);
    CHECK(coopRound.state.enemies[1].unit.poison == 2);
    CHECK(coopRound.state.players[1].activePowers.size() == 2);
}

} // namespace

int main() {
    const std::pair<const char*, void (*)()> tests[] = {
        {"registry and configuration validation", testRegistryAndConfig},
        {"V1 combat, costs, piles, poison, healing and block retention", testV1Combat},
        {"V1 target types, poison removal, hand cap and effect sources", testSourceAndV1Effects},
        {"seven statuses, stacking, decay and card modifiers", testStatusesAndCardDamage},
        {"multi-target previews, enemy statuses and ally block", testIntentAndEnemyStatuses},
        {"zero and wide intermediate damage", testZeroAndWideDamage},
        {"power lifecycle and card instance integrity", testPowerLifecycle},
        {"random discard, order and deterministic shuffle stream", testRandomDiscard},
        {"cooperative attack counts and relic timing", testAttackCountsAndRelics},
        {"per-hit phase transitions and non-recursive effects", testPhaseTransitions},
        {"poison phase transition and pre-action preview refresh", testPoisonPhaseAndIntentRefresh},
        {"victory, healing order, defeat priority and lethal power", testVictoryAndDefeat},
        {"automatic victory during poison, battle start and opening turn", testAutomaticVictory},
        {"invalid effects, exceptions and integer overflow", testInvalidEffectsAndOverflow},
        {"random rollback and failed start retry", testRandomRollbackAndStartRetry},
        {"invalid phase, enemy action and intent rollback", testInvalidTransitionsAndEnemyActions},
        {"victory rollback and dead relic owners", testVictoryRollbackAndDeadOwners},
        {"enemy retargeting and turn progression after player death", testEnemyRetargetAndTurnProgression},
        {"real B content registration, 50 cards, enemies and battles", testRealContent}
    };

    std::size_t passed = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "[PASS] " << test.first << '\n';
            ++passed;
        } catch (const std::exception& error) {
            std::cerr << "[FAIL] " << test.first << ": " << error.what() << '\n';
        }
    }
    const auto total = sizeof(tests) / sizeof(tests[0]);
    std::cout << passed << '/' << total << " test groups passed\n";
    return passed == total ? 0 : 1;
}
