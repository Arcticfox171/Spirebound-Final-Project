#pragma once

// Header-only adapter bridging Classes/battle/BattleEngine.h to lan::Battle.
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

    // Privacy default: hide teammate's hand cards (still sends handCount).
    bool revealAllyHand = false;

    // Maximum trailing BattleEvents synced in each snapshot (further trimmed
    // automatically by battle_wire::encodeView if needed to fit maxPayloadBytes).
    std::size_t maxRecentEvents = 40;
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

    // Read-only accessors for host-side inspection or tests.
    const battle::BattleEngine* engine() const noexcept { return engine_.get(); }
    const battle::ContentRegistry& content() const noexcept { return content_; }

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

    static battle_wire::Phase toWirePhase(battle::BattlePhase phase) noexcept {
        switch (phase) {
            case battle::BattlePhase::NotStarted: return battle_wire::Phase::NotStarted;
            case battle::BattlePhase::PlayerTurn: return battle_wire::Phase::PlayerTurn;
            case battle::BattlePhase::EnemyTurn: return battle_wire::Phase::EnemyTurn;
            case battle::BattlePhase::Finished: return battle_wire::Phase::Finished;
        }
        return battle_wire::Phase::NotStarted;
    }

    static battle_wire::Outcome toWireOutcome(battle::BattleOutcome outcome) noexcept {
        switch (outcome) {
            case battle::BattleOutcome::Undecided: return battle_wire::Outcome::Undecided;
            case battle::BattleOutcome::Victory: return battle_wire::Outcome::Victory;
            case battle::BattleOutcome::Defeat: return battle_wire::Outcome::Defeat;
        }
        return battle_wire::Outcome::Undecided;
    }

    static battle_wire::EnemyIntentType toWireIntentType(battle::EnemyIntentType type) noexcept {
        switch (type) {
            case battle::EnemyIntentType::Attack: return battle_wire::EnemyIntentType::Attack;
            case battle::EnemyIntentType::Defend: return battle_wire::EnemyIntentType::Defend;
            case battle::EnemyIntentType::ApplyPoison: return battle_wire::EnemyIntentType::ApplyPoison;
            case battle::EnemyIntentType::Other: return battle_wire::EnemyIntentType::Other;
        }
        return battle_wire::EnemyIntentType::Other;
    }

    static battle_wire::HpLossCause toWireHpLossCause(battle::HpLossCause cause) noexcept {
        switch (cause) {
            case battle::HpLossCause::Direct: return battle_wire::HpLossCause::Direct;
            case battle::HpLossCause::Poison: return battle_wire::HpLossCause::Poison;
        }
        return battle_wire::HpLossCause::Direct;
    }

    static battle_wire::UnitView projectUnit(const battle::UnitState& unit) noexcept {
        battle_wire::UnitView out;
        out.id = unit.id;
        out.hp = unit.hp;
        out.maxHp = unit.maxHp;
        out.block = unit.block;
        out.poison = unit.poison;
        out.blockRetainPercent = unit.blockRetainPercent;
        return out;
    }

    static battle_wire::EnemyIntentView projectIntent(const battle::EnemyIntent& intent) {
        battle_wire::EnemyIntentView out;
        out.actionId = intent.actionId;
        out.type = toWireIntentType(intent.type);
        out.targetIds = intent.targetIds;
        out.amount = intent.amount;
        return out;
    }

    static std::vector<battle_wire::CardView> projectCards(const std::vector<battle::CardInstance>& cards) {
        std::vector<battle_wire::CardView> out;
        out.reserve(cards.size());
        for (const auto& card : cards) {
            out.push_back(battle_wire::CardView{card.id, card.definitionId});
        }
        return out;
    }

    static battle_wire::EventView projectEvent(
        const battle::BattleEvent& ev, battle::EntityId viewerId, bool revealAllyHand) {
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
                out.v1 = static_cast<int>(toWirePhase(data.phase));
            } else if constexpr (std::is_same_v<T, battle::TurnEnded>) {
                out.kind = battle_wire::EventKind::TurnEnded;
                out.unitId = data.unitId;
                out.v1 = static_cast<int>(toWirePhase(data.phase));
            } else if constexpr (std::is_same_v<T, battle::CardDrawn>) {
                out.kind = battle_wire::EventKind::CardDrawn;
                out.unitId = data.playerId;
                if (data.playerId == viewerId || revealAllyHand) {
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
                out.v2 = static_cast<int>(toWireHpLossCause(data.cause));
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
                if (data.intent.has_value()) out.intent = projectIntent(*data.intent);
            } else if constexpr (std::is_same_v<T, battle::EnemyAction>) {
                out.kind = battle_wire::EventKind::EnemyAction;
                out.unitId = data.enemyId;
                out.intent = projectIntent(data.intent);
            } else if constexpr (std::is_same_v<T, battle::UnitDied>) {
                out.kind = battle_wire::EventKind::UnitDied;
                out.unitId = data.unitId;
            } else if constexpr (std::is_same_v<T, battle::BattleEnded>) {
                out.kind = battle_wire::EventKind::BattleEnded;
                out.v1 = static_cast<int>(toWireOutcome(data.outcome));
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
        view.phase = toWirePhase(st.phase);
        view.outcome = toWireOutcome(st.outcome);
        view.viewerPlayerId = viewerId;

        view.players.reserve(st.players.size());
        for (const auto& p : st.players) {
            battle_wire::PlayerView pv;
            pv.unit = projectUnit(p.unit);
            pv.characterId = p.characterId;
            pv.energy = p.energy;
            pv.turnEnded = p.turnEnded;
            pv.relics = p.relics;
            pv.drawPileCount = static_cast<std::uint32_t>(p.drawPile.size());
            pv.handCount = static_cast<std::uint32_t>(p.hand.size());
            if (p.unit.id == viewerId || options_.revealAllyHand) {
                pv.hand = projectCards(p.hand);
            }
            pv.discardPile = projectCards(p.discardPile);
            pv.exhaustPile = projectCards(p.exhaustPile);
            view.players.push_back(std::move(pv));
        }

        view.enemies.reserve(st.enemies.size());
        for (const auto& e : st.enemies) {
            battle_wire::EnemyView ev;
            ev.unit = projectUnit(e.unit);
            ev.definitionId = e.definitionId;
            if (e.intent.has_value()) ev.intent = projectIntent(*e.intent);
            view.enemies.push_back(std::move(ev));
        }

        if (!log.empty()) {
            view.latestEventSequence = log.back().sequence;
            const std::size_t keep = std::min(log.size(), options_.maxRecentEvents);
            const std::size_t startIdx = log.size() - keep;
            view.recentEvents.reserve(keep);
            for (std::size_t i = startIdx; i < log.size(); ++i) {
                view.recentEvents.push_back(
                    projectEvent(log[i], viewerId, options_.revealAllyHand));
            }
        }
        return view;
    }
};

}  // namespace lan
