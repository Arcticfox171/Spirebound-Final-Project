#pragma once

// Header-only adapter bridging Classes/battle/BattleEngine.h (v2) to lan::Battle
// and reconstructing BattleState / BattleEvent on guest clients for ui::IBattleSession.
// Include this header only in targets that have Classes/ on their include path
// and compile with C++17 or newer.

#include "battle/BattleEngine.h"
#include "lan/BattleProtocol.h"
#include "lan/Session.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace lan {
namespace detail {

template <typename>
inline constexpr bool kAlwaysFalse = false;

inline battle_wire::Phase toWirePhase(battle::BattlePhase phase) noexcept {
    switch (phase) {
        case battle::BattlePhase::NotStarted: return battle_wire::Phase::NotStarted;
        case battle::BattlePhase::PlayerTurn: return battle_wire::Phase::PlayerTurn;
        case battle::BattlePhase::EnemyTurn: return battle_wire::Phase::EnemyTurn;
        case battle::BattlePhase::Finished: return battle_wire::Phase::Finished;
    }
    return battle_wire::Phase::NotStarted;
}

inline battle::BattlePhase fromWirePhase(battle_wire::Phase phase) noexcept {
    switch (phase) {
        case battle_wire::Phase::NotStarted: return battle::BattlePhase::NotStarted;
        case battle_wire::Phase::PlayerTurn: return battle::BattlePhase::PlayerTurn;
        case battle_wire::Phase::EnemyTurn: return battle::BattlePhase::EnemyTurn;
        case battle_wire::Phase::Finished: return battle::BattlePhase::Finished;
    }
    return battle::BattlePhase::NotStarted;
}

inline battle_wire::Outcome toWireOutcome(battle::BattleOutcome outcome) noexcept {
    switch (outcome) {
        case battle::BattleOutcome::Undecided: return battle_wire::Outcome::Undecided;
        case battle::BattleOutcome::Victory: return battle_wire::Outcome::Victory;
        case battle::BattleOutcome::Defeat: return battle_wire::Outcome::Defeat;
    }
    return battle_wire::Outcome::Undecided;
}

inline battle::BattleOutcome fromWireOutcome(battle_wire::Outcome outcome) noexcept {
    switch (outcome) {
        case battle_wire::Outcome::Undecided: return battle::BattleOutcome::Undecided;
        case battle_wire::Outcome::Victory: return battle::BattleOutcome::Victory;
        case battle_wire::Outcome::Defeat: return battle::BattleOutcome::Defeat;
    }
    return battle::BattleOutcome::Undecided;
}

inline battle_wire::EnemyIntentType toWireIntentType(battle::EnemyIntentType type) noexcept {
    switch (type) {
        case battle::EnemyIntentType::Attack: return battle_wire::EnemyIntentType::Attack;
        case battle::EnemyIntentType::Defend: return battle_wire::EnemyIntentType::Defend;
        case battle::EnemyIntentType::ApplyPoison: return battle_wire::EnemyIntentType::ApplyPoison;
        case battle::EnemyIntentType::Other: return battle_wire::EnemyIntentType::Other;
    }
    return battle_wire::EnemyIntentType::Other;
}

inline battle::EnemyIntentType fromWireIntentType(battle_wire::EnemyIntentType type) noexcept {
    switch (type) {
        case battle_wire::EnemyIntentType::Attack: return battle::EnemyIntentType::Attack;
        case battle_wire::EnemyIntentType::Defend: return battle::EnemyIntentType::Defend;
        case battle_wire::EnemyIntentType::ApplyPoison: return battle::EnemyIntentType::ApplyPoison;
        case battle_wire::EnemyIntentType::Other: return battle::EnemyIntentType::Other;
    }
    return battle::EnemyIntentType::Other;
}

inline battle_wire::HpLossCause toWireHpLossCause(battle::HpLossCause cause) noexcept {
    switch (cause) {
        case battle::HpLossCause::Direct: return battle_wire::HpLossCause::Direct;
        case battle::HpLossCause::Poison: return battle_wire::HpLossCause::Poison;
    }
    return battle_wire::HpLossCause::Direct;
}

inline battle::HpLossCause fromWireHpLossCause(int value) noexcept {
    return value == static_cast<int>(battle_wire::HpLossCause::Poison)
               ? battle::HpLossCause::Poison
               : battle::HpLossCause::Direct;
}

inline battle_wire::StatusType toWireStatusType(battle::StatusType type) noexcept {
    switch (type) {
        case battle::StatusType::Strength: return battle_wire::StatusType::Strength;
        case battle::StatusType::Dexterity: return battle_wire::StatusType::Dexterity;
        case battle::StatusType::Vulnerable: return battle_wire::StatusType::Vulnerable;
        case battle::StatusType::Weak: return battle_wire::StatusType::Weak;
        case battle::StatusType::Metallicize: return battle_wire::StatusType::Metallicize;
        case battle::StatusType::Barricade: return battle_wire::StatusType::Barricade;
        case battle::StatusType::NoxiousFumes: return battle_wire::StatusType::NoxiousFumes;
    }
    return battle_wire::StatusType::Strength;
}

inline battle::StatusType fromWireStatusType(battle_wire::StatusType type) noexcept {
    switch (type) {
        case battle_wire::StatusType::Strength: return battle::StatusType::Strength;
        case battle_wire::StatusType::Dexterity: return battle::StatusType::Dexterity;
        case battle_wire::StatusType::Vulnerable: return battle::StatusType::Vulnerable;
        case battle_wire::StatusType::Weak: return battle::StatusType::Weak;
        case battle_wire::StatusType::Metallicize: return battle::StatusType::Metallicize;
        case battle_wire::StatusType::Barricade: return battle::StatusType::Barricade;
        case battle_wire::StatusType::NoxiousFumes: return battle::StatusType::NoxiousFumes;
    }
    return battle::StatusType::Strength;
}

inline battle_wire::UnitView projectUnit(const battle::UnitState& unit) noexcept {
    battle_wire::UnitView out;
    out.id = unit.id;
    out.hp = unit.hp;
    out.maxHp = unit.maxHp;
    out.block = unit.block;
    out.poison = unit.poison;
    out.blockRetainPercent = unit.blockRetainPercent;
    out.strength = unit.strength;
    out.dexterity = unit.dexterity;
    out.vulnerable = unit.vulnerable;
    out.weak = unit.weak;
    out.metallicize = unit.metallicize;
    out.barricade = unit.barricade;
    out.noxiousFumes = unit.noxiousFumes;
    return out;
}

inline battle::UnitState restoreUnit(const battle_wire::UnitView& unit) noexcept {
    battle::UnitState out;
    out.id = unit.id;
    out.hp = unit.hp;
    out.maxHp = unit.maxHp;
    out.block = unit.block;
    out.poison = unit.poison;
    out.blockRetainPercent = unit.blockRetainPercent;
    out.strength = unit.strength;
    out.dexterity = unit.dexterity;
    out.vulnerable = unit.vulnerable;
    out.weak = unit.weak;
    out.metallicize = unit.metallicize;
    out.barricade = unit.barricade;
    out.noxiousFumes = unit.noxiousFumes;
    return out;
}

inline battle_wire::EnemyIntentView projectIntent(const battle::EnemyIntent& intent) {
    battle_wire::EnemyIntentView out;
    out.actionId = intent.actionId;
    out.type = toWireIntentType(intent.type);
    out.targetIds = intent.targetIds;
    out.amount = intent.amount;
    out.estimatedDamageByTarget = intent.estimatedDamageByTarget;
    return out;
}

inline battle::EnemyIntent restoreIntent(const battle_wire::EnemyIntentView& intent) {
    battle::EnemyIntent out;
    out.actionId = intent.actionId;
    out.type = fromWireIntentType(intent.type);
    out.targetIds = intent.targetIds;
    out.amount = intent.amount;
    out.estimatedDamageByTarget = intent.estimatedDamageByTarget;
    return out;
}

inline std::vector<battle_wire::CardView> projectCards(
    const std::vector<battle::CardInstance>& cards) {
    std::vector<battle_wire::CardView> out;
    out.reserve(cards.size());
    for (const auto& card : cards) {
        out.push_back(battle_wire::CardView{card.id, card.definitionId});
    }
    return out;
}

inline std::vector<battle::CardInstance> restoreCards(
    const std::vector<battle_wire::CardView>& cards) {
    std::vector<battle::CardInstance> out;
    out.reserve(cards.size());
    for (const auto& card : cards) {
        out.push_back(battle::CardInstance{card.id, card.definitionId});
    }
    return out;
}

}  // namespace detail

inline std::string battleErrorCode(battle::BattleError error) {
    switch (error) {
        case battle::BattleError::None: return {};
        case battle::BattleError::InvalidConfig: return battle_wire::error::kInvalidConfig;
        case battle::BattleError::InvalidContent: return battle_wire::error::kInvalidContent;
        case battle::BattleError::BattleNotStarted: return battle_wire::error::kBattleNotStarted;
        case battle::BattleError::BattleAlreadyStarted: return battle_wire::error::kBattleAlreadyStarted;
        case battle::BattleError::BattleAlreadyFinished: return battle_wire::error::kBattleAlreadyFinished;
        case battle::BattleError::WrongPhase: return battle_wire::error::kWrongPhase;
        case battle::BattleError::InvalidPlayer: return battle_wire::error::kInvalidPlayer;
        case battle::BattleError::PlayerDead: return battle_wire::error::kPlayerDead;
        case battle::BattleError::TurnAlreadyEnded: return battle_wire::error::kTurnAlreadyEnded;
        case battle::BattleError::CardNotInHand: return battle_wire::error::kCardNotInHand;
        case battle::BattleError::NotEnoughEnergy: return battle_wire::error::kNotEnoughEnergy;
        case battle::BattleError::InvalidTarget: return battle_wire::error::kInvalidTarget;
    }
    return "rejected";
}

inline std::optional<battle::BattleError> battleErrorFromCode(const std::string& code) {
    if (code.empty()) return battle::BattleError::None;
    if (code == battle_wire::error::kInvalidConfig) return battle::BattleError::InvalidConfig;
    if (code == battle_wire::error::kInvalidContent) return battle::BattleError::InvalidContent;
    if (code == battle_wire::error::kBattleNotStarted) return battle::BattleError::BattleNotStarted;
    if (code == battle_wire::error::kBattleAlreadyStarted) return battle::BattleError::BattleAlreadyStarted;
    if (code == battle_wire::error::kBattleAlreadyFinished) return battle::BattleError::BattleAlreadyFinished;
    if (code == battle_wire::error::kWrongPhase) return battle::BattleError::WrongPhase;
    if (code == battle_wire::error::kInvalidPlayer) return battle::BattleError::InvalidPlayer;
    if (code == battle_wire::error::kPlayerDead) return battle::BattleError::PlayerDead;
    if (code == battle_wire::error::kTurnAlreadyEnded) return battle::BattleError::TurnAlreadyEnded;
    if (code == battle_wire::error::kCardNotInHand) return battle::BattleError::CardNotInHand;
    if (code == battle_wire::error::kNotEnoughEnergy) return battle::BattleError::NotEnoughEnergy;
    if (code == battle_wire::error::kInvalidTarget) return battle::BattleError::InvalidTarget;
    return std::nullopt;
}

// Encodes a battle::BattleCommand into a single-line wire payload for Session::act().
// Note: playerId is omitted from the wire payload; the host derives it from the TCP Seat.
inline std::string toWireCommand(const battle::BattleCommand& command) {
    battle_wire::Command wireCmd;
    if (const auto* play = std::get_if<battle::PlayCard>(&command.operation)) {
        wireCmd.kind = battle_wire::CommandKind::PlayCard;
        wireCmd.cardInstanceId = play->cardInstanceId;
        wireCmd.targetId = play->targetId;
    } else {
        wireCmd.kind = battle_wire::CommandKind::EndTurn;
    }
    return battle_wire::encodeCommand(wireCmd);
}

// Reconstructs a BattleState snapshot on the guest side (for ui::IBattleSession / BattleScene).
// Viewer's drawPile contains real remaining cards sorted by (definitionId, id);
// ally's drawPile and hand remain empty for the other seat.
inline battle::BattleState toBattleState(const battle_wire::View& view) {
    battle::BattleState state;
    state.rules.energyPerTurn = view.rules.energyPerTurn;
    state.rules.cardsPerTurn = view.rules.cardsPerTurn;
    state.rules.maxHandSize = view.rules.maxHandSize;
    state.round = view.round;
    state.revision = view.battleRevision;
    state.phase = detail::fromWirePhase(view.phase);
    state.outcome = detail::fromWireOutcome(view.outcome);

    state.players.reserve(view.players.size());
    for (const auto& pv : view.players) {
        battle::PlayerState p;
        p.unit = detail::restoreUnit(pv.unit);
        p.characterId = pv.characterId;
        p.energy = pv.energy;
        p.turnEnded = pv.turnEnded;
        p.relics = pv.relics;
        p.drawPile = detail::restoreCards(pv.drawPile);
        p.hand = detail::restoreCards(pv.hand);
        p.discardPile = detail::restoreCards(pv.discardPile);
        p.exhaustPile = detail::restoreCards(pv.exhaustPile);
        p.activePowers = detail::restoreCards(pv.activePowers);
        p.attacksPlayedThisTurn = pv.attacksPlayedThisTurn;
        state.players.push_back(std::move(p));
    }

    state.enemies.reserve(view.enemies.size());
    for (const auto& ev : view.enemies) {
        battle::EnemyState e;
        e.unit = detail::restoreUnit(ev.unit);
        e.definitionId = ev.definitionId;
        if (ev.intent.has_value()) e.intent = detail::restoreIntent(*ev.intent);
        e.phaseIndex = ev.phaseIndex;
        state.enemies.push_back(std::move(e));
    }
    return state;
}

inline battle::BattleEvent toBattleEvent(const battle_wire::EventView& ev) {
    battle::BattleEvent out;
    out.sequence = ev.sequence;
    out.revision = ev.revision;
    out.round = ev.round;
    out.sourceId = ev.sourceId;
    out.sourceCardInstanceId = ev.sourceCardInstanceId;
    out.sourceRelicId = ev.sourceRelicId;

    switch (ev.kind) {
        case battle_wire::EventKind::BattleStarted:
            out.data = battle::BattleStarted{};
            break;
        case battle_wire::EventKind::TurnStarted:
            out.data = battle::TurnStarted{
                ev.unitId, detail::fromWirePhase(static_cast<battle_wire::Phase>(ev.v1))};
            break;
        case battle_wire::EventKind::TurnEnded:
            out.data = battle::TurnEnded{
                ev.unitId, detail::fromWirePhase(static_cast<battle_wire::Phase>(ev.v1))};
            break;
        case battle_wire::EventKind::CardDrawn:
            out.data = battle::CardDrawn{
                ev.unitId, battle::CardInstance{ev.cardInstanceId, ev.text}};
            break;
        case battle_wire::EventKind::CardPlayed:
            out.data = battle::CardPlayed{
                ev.unitId, battle::CardInstance{ev.cardInstanceId, ev.text}, ev.targetId};
            break;
        case battle_wire::EventKind::CardDiscarded:
            out.data = battle::CardDiscarded{
                ev.unitId, battle::CardInstance{ev.cardInstanceId, ev.text}};
            break;
        case battle_wire::EventKind::CardExhausted:
            out.data = battle::CardExhausted{
                ev.unitId, battle::CardInstance{ev.cardInstanceId, ev.text}};
            break;
        case battle_wire::EventKind::DeckShuffled:
            out.data = battle::DeckShuffled{ev.unitId, ev.count};
            break;
        case battle_wire::EventKind::EnergyChanged:
            out.data = battle::EnergyChanged{ev.unitId, ev.v1, ev.v2};
            break;
        case battle_wire::EventKind::DamageDealt:
            out.data = battle::DamageDealt{ev.unitId, ev.v1, ev.v2, ev.v3};
            break;
        case battle_wire::EventKind::BlockGained:
            out.data = battle::BlockGained{ev.unitId, ev.v1};
            break;
        case battle_wire::EventKind::BlockLost:
            out.data = battle::BlockLost{ev.unitId, ev.v1};
            break;
        case battle_wire::EventKind::HpLost:
            out.data = battle::HpLost{ev.unitId, ev.v1, detail::fromWireHpLossCause(ev.v2)};
            break;
        case battle_wire::EventKind::HpHealed:
            out.data = battle::HpHealed{ev.unitId, ev.v1};
            break;
        case battle_wire::EventKind::PoisonChanged:
            out.data = battle::PoisonChanged{ev.unitId, ev.v1, ev.v2};
            break;
        case battle_wire::EventKind::RelicTriggered:
            out.data = battle::RelicTriggered{ev.unitId, ev.text, ev.count};
            break;
        case battle_wire::EventKind::EnemyIntentChanged: {
            std::optional<battle::EnemyIntent> intent;
            if (ev.intent.has_value()) intent = detail::restoreIntent(*ev.intent);
            out.data = battle::EnemyIntentChanged{ev.unitId, std::move(intent)};
            break;
        }
        case battle_wire::EventKind::EnemyAction: {
            battle::EnemyIntent intent;
            if (ev.intent.has_value()) intent = detail::restoreIntent(*ev.intent);
            out.data = battle::EnemyAction{ev.unitId, std::move(intent)};
            break;
        }
        case battle_wire::EventKind::UnitDied:
            out.data = battle::UnitDied{ev.unitId};
            break;
        case battle_wire::EventKind::BattleEnded:
            out.data = battle::BattleEnded{
                detail::fromWireOutcome(static_cast<battle_wire::Outcome>(ev.v1))};
            break;
        case battle_wire::EventKind::PowerActivated:
            out.data = battle::PowerActivated{
                ev.unitId, battle::CardInstance{ev.cardInstanceId, ev.text}};
            break;
        case battle_wire::EventKind::AttackCountChanged:
            out.data = battle::AttackCountChanged{ev.unitId, ev.v1, ev.v2};
            break;
        case battle_wire::EventKind::StatusChanged:
            out.data = battle::StatusChanged{
                ev.unitId, detail::fromWireStatusType(ev.statusType), ev.v1, ev.v2};
            break;
        case battle_wire::EventKind::EnemyPhaseChanged:
            out.data = battle::EnemyPhaseChanged{ev.unitId, ev.v1, ev.v2};
            break;
        case battle_wire::EventKind::VictoryDecided:
            out.data = battle::VictoryDecided{};
            break;
    }
    return out;
}

inline std::vector<battle::BattleEvent> toBattleEvents(const battle_wire::View& view) {
    std::vector<battle::BattleEvent> events;
    events.reserve(view.recentEvents.size());
    for (const auto& ev : view.recentEvents) {
        events.push_back(toBattleEvent(ev));
    }
    return events;
}

// Helper for assembling a 2-player BattleConfig from registered CharacterDefinitions
// and a fixed coop enemy encounter.
inline std::optional<battle::BattleConfig> makeDefaultCoopConfig(
    const std::array<Player, 2>& players,
    const battle::ContentRegistry& content,
    std::vector<battle::EnemySetup> enemies,
    battle::BattleRules rules = {},
    std::uint32_t randomSeed = 0) {
    battle::BattleConfig config;
    config.rules = rules;
    config.enemies = std::move(enemies);
    config.randomSeed = randomSeed;
    config.players.reserve(2);
    for (const auto& player : players) {
        const auto found = content.findCharacter(player.character);
        if (!found.has_value()) return std::nullopt;
        const auto& def = found->get();
        battle::PlayerSetup setup;
        setup.characterId = def.id;
        setup.maxHp = def.maxHp;
        setup.deck = def.startingDeck;
        setup.relics = def.startingRelics;
        setup.blockRetainPercent = def.blockRetainPercent;
        config.players.push_back(std::move(setup));
    }
    return config;
}

struct BattleAdapterOptions {
    // Required factory producing a 2-player BattleConfig for each match start.
    // Return std::nullopt if the chosen characters cannot build a valid config.
    std::function<std::optional<battle::BattleConfig>(
        const std::array<Player, 2>& players,
        const battle::ContentRegistry& content)> buildConfig;

    // BattleConfig treats 0 as a fixed seed too. Random matches are opt-in.
    bool randomizeZeroSeed = false;
};

class BattleEngineAdapter final : public Battle {
public:
    BattleEngineAdapter(battle::ContentRegistry content, BattleAdapterOptions options)
        : content_(std::move(content)),
          options_(std::move(options)),
          seedGenerator_(options_.randomizeZeroSeed ? std::random_device{}() : std::mt19937::default_seed) {}

    std::string start(const std::array<Player, 2>& players) override {
        if (!options_.buildConfig) return battle_wire::error::kInvalidConfig;
        auto maybeConfig = options_.buildConfig(players, content_);
        if (!maybeConfig.has_value()) return battle_wire::error::kInvalidContent;

        battle::BattleConfig config = std::move(*maybeConfig);
        if (config.players.size() != 2) return battle_wire::error::kInvalidConfig;
        if (options_.randomizeZeroSeed && config.randomSeed == 0) {
            config.randomSeed = nextNonZeroSeed();
        }

        // BattleEngine binds to one battle after startBattle succeeds, so every
        // rematch constructs a fresh engine instance.
        auto nextEngine = std::make_unique<battle::BattleEngine>(content_);
        const auto result = nextEngine->startBattle(config);
        if (!result.status.succeeded()) {
            return battleErrorCode(result.status.error);
        }
        engine_ = std::move(nextEngine);
        return {};
    }

    std::string act(Seat actor, const std::string& command) override {
        if (!engine_) return battle_wire::error::kBattleNotStarted;
        battle_wire::Command parsed;
        if (!battle_wire::decodeCommand(command, parsed)) return "bad_action";

        battle::BattleCommand cmd;
        // BattleEngine assigns EntityId from 1 in BattleConfig::players order:
        // Seat::Host -> 1, Seat::Guest -> 2.
        cmd.playerId = seatToEntityId(actor);
        if (parsed.kind == battle_wire::CommandKind::EndTurn) {
            cmd.operation = battle::EndTurn{};
        } else {
            battle::PlayCard play;
            play.cardInstanceId = parsed.cardInstanceId;
            play.targetId = parsed.targetId;
            cmd.operation = play;
        }

        const auto result = engine_->execute(cmd);
        if (!result.status.succeeded()) {
            return battleErrorCode(result.status.error);
        }
        return {};
    }

    bool finished() const override {
        return engine_ != nullptr && engine_->isFinished();
    }

    const battle::BattleState& state() const { return engine_->getState(); }

    const auto& log() const { return engine_->getLog(); }

    bool returnPlayer(Seat seat) {
        return engine_->returnPlayer(seatToEntityId(seat)).status.succeeded();
    }

    // Only include the recent, seat-filtered history visible in the log panel.
    battle_wire::View checkpoint(Seat viewer, std::size_t count) const {
        auto view = projectView(viewer);
        const auto& events = log();
        view.recentEvents.clear();
        for (auto i = events.size() - std::min(count, events.size()); i < events.size(); ++i)
            view.recentEvents.push_back(projectEvent(events[i], seatToEntityId(viewer)));
        return view;
    }

    std::string withdraw(Seat seat) {
        const auto result = engine_->withdrawPlayer(seatToEntityId(seat));
        return result.status.succeeded() ? std::string{} : battleErrorCode(result.status.error);
    }

    std::uint64_t actionEpoch() const override {
        if (!engine_) return 0;
        const auto& st = engine_->getState();
        if (st.phase != battle::BattlePhase::PlayerTurn || st.round == 0) return 0;
        return static_cast<std::uint64_t>(st.round);
    }

    std::string viewFor(Seat viewer) const override {
        if (!engine_) return {};
        return battle_wire::encodeView(projectView(viewer), maxPayloadBytes);
    }

    static constexpr battle::EntityId seatToEntityId(Seat seat) noexcept {
        return seat == Seat::Host ? 1u : 2u;
    }

private:
    battle::ContentRegistry content_;
    BattleAdapterOptions options_;
    std::mt19937 seedGenerator_;
    std::unique_ptr<battle::BattleEngine> engine_;

    std::uint32_t nextNonZeroSeed() {
        std::uint32_t value = seedGenerator_();
        return value == 0 ? 1u : value;
    }

    static battle_wire::EventView projectEvent(
        const battle::BattleEvent& ev, battle::EntityId viewerId) {
        battle_wire::EventView out;
        out.sequence = ev.sequence;
        out.revision = ev.revision;
        out.round = ev.round;
        out.sourceId = ev.sourceId;
        out.sourceCardInstanceId = ev.sourceCardInstanceId;
        out.sourceRelicId = ev.sourceRelicId;

        std::visit([&](const auto& data) {
            using T = std::decay_t<decltype(data)>;
            if constexpr (std::is_same_v<T, battle::BattleStarted>) {
                out.kind = battle_wire::EventKind::BattleStarted;
            } else if constexpr (std::is_same_v<T, battle::TurnStarted>) {
                out.kind = battle_wire::EventKind::TurnStarted;
                out.unitId = data.unitId;
                out.v1 = static_cast<int>(detail::toWirePhase(data.phase));
            } else if constexpr (std::is_same_v<T, battle::TurnEnded>) {
                out.kind = battle_wire::EventKind::TurnEnded;
                out.unitId = data.unitId;
                out.v1 = static_cast<int>(detail::toWirePhase(data.phase));
            } else if constexpr (std::is_same_v<T, battle::CardDrawn>) {
                out.kind = battle_wire::EventKind::CardDrawn;
                out.unitId = data.playerId;
                if (data.playerId == viewerId) {
                    out.cardInstanceId = data.card.id;
                    out.text = data.card.definitionId;
                } else if (out.sourceCardInstanceId == data.card.id) {
                    out.sourceCardInstanceId.reset();
                }
            } else if constexpr (std::is_same_v<T, battle::CardPlayed>) {
                out.kind = battle_wire::EventKind::CardPlayed;
                out.unitId = data.playerId;
                out.cardInstanceId = data.card.id;
                out.text = data.card.definitionId;
                out.targetId = data.targetId;
            } else if constexpr (std::is_same_v<T, battle::CardDiscarded>) {
                out.kind = battle_wire::EventKind::CardDiscarded;
                out.unitId = data.playerId;
                out.cardInstanceId = data.card.id;
                out.text = data.card.definitionId;
            } else if constexpr (std::is_same_v<T, battle::CardExhausted>) {
                out.kind = battle_wire::EventKind::CardExhausted;
                out.unitId = data.playerId;
                out.cardInstanceId = data.card.id;
                out.text = data.card.definitionId;
            } else if constexpr (std::is_same_v<T, battle::DeckShuffled>) {
                out.kind = battle_wire::EventKind::DeckShuffled;
                out.unitId = data.playerId;
                out.count = data.cardCount;
            } else if constexpr (std::is_same_v<T, battle::EnergyChanged>) {
                out.kind = battle_wire::EventKind::EnergyChanged;
                out.unitId = data.playerId;
                out.v1 = data.previousEnergy;
                out.v2 = data.currentEnergy;
            } else if constexpr (std::is_same_v<T, battle::DamageDealt>) {
                out.kind = battle_wire::EventKind::DamageDealt;
                out.unitId = data.targetId;
                out.v1 = data.incomingDamage;
                out.v2 = data.blockAbsorbed;
                out.v3 = data.hpLost;
            } else if constexpr (std::is_same_v<T, battle::BlockGained>) {
                out.kind = battle_wire::EventKind::BlockGained;
                out.unitId = data.targetId;
                out.v1 = data.amount;
            } else if constexpr (std::is_same_v<T, battle::BlockLost>) {
                out.kind = battle_wire::EventKind::BlockLost;
                out.unitId = data.targetId;
                out.v1 = data.amount;
            } else if constexpr (std::is_same_v<T, battle::HpLost>) {
                out.kind = battle_wire::EventKind::HpLost;
                out.unitId = data.targetId;
                out.v1 = data.amount;
                out.v2 = static_cast<int>(detail::toWireHpLossCause(data.cause));
            } else if constexpr (std::is_same_v<T, battle::HpHealed>) {
                out.kind = battle_wire::EventKind::HpHealed;
                out.unitId = data.targetId;
                out.v1 = data.amount;
            } else if constexpr (std::is_same_v<T, battle::PoisonChanged>) {
                out.kind = battle_wire::EventKind::PoisonChanged;
                out.unitId = data.targetId;
                out.v1 = data.previousStacks;
                out.v2 = data.currentStacks;
            } else if constexpr (std::is_same_v<T, battle::RelicTriggered>) {
                out.kind = battle_wire::EventKind::RelicTriggered;
                out.unitId = data.ownerId;
                out.text = data.relicId;
                out.count = data.triggerSequence;
            } else if constexpr (std::is_same_v<T, battle::EnemyIntentChanged>) {
                out.kind = battle_wire::EventKind::EnemyIntentChanged;
                out.unitId = data.enemyId;
                if (data.intent.has_value()) out.intent = detail::projectIntent(*data.intent);
            } else if constexpr (std::is_same_v<T, battle::EnemyAction>) {
                out.kind = battle_wire::EventKind::EnemyAction;
                out.unitId = data.enemyId;
                out.intent = detail::projectIntent(data.intent);
            } else if constexpr (std::is_same_v<T, battle::UnitDied>) {
                out.kind = battle_wire::EventKind::UnitDied;
                out.unitId = data.unitId;
            } else if constexpr (std::is_same_v<T, battle::BattleEnded>) {
                out.kind = battle_wire::EventKind::BattleEnded;
                out.v1 = static_cast<int>(detail::toWireOutcome(data.outcome));
            } else if constexpr (std::is_same_v<T, battle::PowerActivated>) {
                out.kind = battle_wire::EventKind::PowerActivated;
                out.unitId = data.playerId;
                out.cardInstanceId = data.card.id;
                out.text = data.card.definitionId;
            } else if constexpr (std::is_same_v<T, battle::AttackCountChanged>) {
                out.kind = battle_wire::EventKind::AttackCountChanged;
                out.unitId = data.playerId;
                out.v1 = data.previousCount;
                out.v2 = data.currentCount;
            } else if constexpr (std::is_same_v<T, battle::StatusChanged>) {
                out.kind = battle_wire::EventKind::StatusChanged;
                out.unitId = data.targetId;
                out.statusType = detail::toWireStatusType(data.type);
                out.v1 = data.previousValue;
                out.v2 = data.currentValue;
            } else if constexpr (std::is_same_v<T, battle::EnemyPhaseChanged>) {
                out.kind = battle_wire::EventKind::EnemyPhaseChanged;
                out.unitId = data.enemyId;
                out.v1 = data.previousPhase;
                out.v2 = data.currentPhase;
            } else if constexpr (std::is_same_v<T, battle::VictoryDecided>) {
                out.kind = battle_wire::EventKind::VictoryDecided;
            } else {
                static_assert(detail::kAlwaysFalse<T>, "Unhandled BattleEventData alternative");
            }
        }, ev.data);

        return out;
    }

    battle_wire::View projectView(Seat viewer) const {
        const auto& st = engine_->getState();
        const auto& log = engine_->getLog();
        const auto viewerId = seatToEntityId(viewer);

        battle_wire::View view;
        view.version = battle_wire::protocolVersion;
        view.rules.energyPerTurn = st.rules.energyPerTurn;
        view.rules.cardsPerTurn = st.rules.cardsPerTurn;
        view.rules.maxHandSize = st.rules.maxHandSize;
        view.round = st.round;
        view.battleRevision = st.revision;
        view.phase = detail::toWirePhase(st.phase);
        view.outcome = detail::toWireOutcome(st.outcome);
        view.viewerPlayerId = viewerId;

        view.players.reserve(st.players.size());
        for (const auto& p : st.players) {
            battle_wire::PlayerView pv;
            pv.unit = detail::projectUnit(p.unit);
            pv.characterId = p.characterId;
            pv.energy = p.energy;
            pv.turnEnded = p.turnEnded;
            pv.relics = p.relics;
            pv.drawPileCount = static_cast<std::uint32_t>(p.drawPile.size());
            if (p.unit.id == viewerId) {
                pv.drawPile = detail::projectCards(p.drawPile);
                std::sort(pv.drawPile.begin(), pv.drawPile.end(),
                          [](const battle_wire::CardView& a, const battle_wire::CardView& b) {
                              return a.definitionId != b.definitionId
                                         ? a.definitionId < b.definitionId
                                         : a.id < b.id;
                          });
            }
            pv.handCount = static_cast<std::uint32_t>(p.hand.size());
            if (p.unit.id == viewerId) {
                pv.hand = detail::projectCards(p.hand);
            }
            pv.discardPile = detail::projectCards(p.discardPile);
            pv.exhaustPile = detail::projectCards(p.exhaustPile);
            pv.activePowers = detail::projectCards(p.activePowers);
            pv.attacksPlayedThisTurn = p.attacksPlayedThisTurn;
            view.players.push_back(std::move(pv));
        }

        view.enemies.reserve(st.enemies.size());
        for (const auto& e : st.enemies) {
            battle_wire::EnemyView ev;
            ev.unit = detail::projectUnit(e.unit);
            ev.definitionId = e.definitionId;
            if (e.intent.has_value()) ev.intent = detail::projectIntent(*e.intent);
            ev.phaseIndex = e.phaseIndex;
            view.enemies.push_back(std::move(ev));
        }

        if (!log.empty()) {
            view.latestEventSequence = log.back().sequence;
            // TCP delivers each revision in order. Send exactly its event batch.
            // A partial batch would replay incorrect damage in BattleScene.
            auto first = log.end();
            while (first != log.begin() && (first - 1)->revision == st.revision) --first;
            view.recentEvents.reserve(static_cast<std::size_t>(log.end() - first));
            for (; first != log.end(); ++first) {
                view.recentEvents.push_back(projectEvent(*first, viewerId));
            }
        }
        return view;
    }
};

}  // namespace lan
