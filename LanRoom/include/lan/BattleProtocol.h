#pragma once

#include "lan/Session.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lan {
namespace battle_wire {

constexpr int protocolVersion = 1;

// Standardized validId-compliant wire error codes mirroring battle::BattleError.
namespace error {
constexpr const char* kInvalidConfig = "invalid_config";
constexpr const char* kInvalidContent = "invalid_content";
constexpr const char* kBattleNotStarted = "battle_not_started";
constexpr const char* kBattleAlreadyStarted = "battle_already_started";
constexpr const char* kBattleAlreadyFinished = "battle_already_finished";
constexpr const char* kWrongPhase = "wrong_phase";
constexpr const char* kInvalidPlayer = "invalid_player";
constexpr const char* kPlayerDead = "player_dead";
constexpr const char* kTurnAlreadyEnded = "turn_already_ended";
constexpr const char* kCardNotInHand = "card_not_in_hand";
constexpr const char* kNotEnoughEnergy = "not_enough_energy";
constexpr const char* kInvalidTarget = "invalid_target";
}  // namespace error

enum class CommandKind : std::uint8_t {
    PlayCard = 0,
    EndTurn = 1
};

struct Command {
    CommandKind kind = CommandKind::EndTurn;
    std::uint64_t cardInstanceId = 0;                 // Positive for PlayCard.
    std::optional<std::uint32_t> targetId = std::nullopt;  // Optional positive EntityId.
};

enum class Phase : std::uint8_t {
    NotStarted = 0,
    PlayerTurn = 1,
    EnemyTurn = 2,
    Finished = 3
};

enum class Outcome : std::uint8_t {
    Undecided = 0,
    Victory = 1,
    Defeat = 2
};

enum class EnemyIntentType : std::uint8_t {
    Attack = 0,
    Defend = 1,
    ApplyPoison = 2,
    Other = 3
};

enum class HpLossCause : std::uint8_t {
    Direct = 0,
    Poison = 1
};

enum class EventKind : std::uint8_t {
    BattleStarted = 0,
    TurnStarted = 1,
    TurnEnded = 2,
    CardDrawn = 3,
    CardPlayed = 4,
    CardDiscarded = 5,
    CardExhausted = 6,
    DeckShuffled = 7,
    EnergyChanged = 8,
    DamageDealt = 9,
    BlockGained = 10,
    BlockLost = 11,
    HpLost = 12,
    HpHealed = 13,
    PoisonChanged = 14,
    RelicTriggered = 15,
    EnemyIntentChanged = 16,
    EnemyAction = 17,
    UnitDied = 18,
    BattleEnded = 19
};

struct CardView {
    std::uint64_t id = 0;
    std::string definitionId;
};

struct UnitView {
    std::uint32_t id = 0;
    int hp = 0;
    int maxHp = 0;
    int block = 0;
    int poison = 0;
    int blockRetainPercent = 0;
};

struct PlayerView {
    UnitView unit;
    std::string characterId;
    int energy = 0;
    bool turnEnded = false;
    std::vector<std::string> relics;
    std::uint32_t drawPileCount = 0;    // Count only; never exposes draw order.
    std::uint32_t handCount = 0;
    std::vector<CardView> hand;         // Populated for viewer (or ally if revealAllyHand).
    std::vector<CardView> discardPile;
    std::vector<CardView> exhaustPile;
};

struct EnemyIntentView {
    std::string actionId;
    EnemyIntentType type = EnemyIntentType::Other;
    std::vector<std::uint32_t> targetIds;
    std::optional<int> amount = std::nullopt;
};

struct EnemyView {
    UnitView unit;
    std::string definitionId;
    std::optional<EnemyIntentView> intent = std::nullopt;
};

struct RulesView {
    int energyPerTurn = 3;
    int cardsPerTurn = 5;
    int maxHandSize = 10;
};

// Compact event summary preserving sequence order for UI battle logs.
// Fields populated depend on kind (see BattleEngineAdapter::projectEvent).
struct EventView {
    std::uint64_t sequence = 0;
    std::uint64_t revision = 0;
    std::uint32_t round = 0;
    EventKind kind = EventKind::BattleStarted;
    std::optional<std::uint32_t> sourceId = std::nullopt;
    std::optional<std::uint64_t> sourceCardInstanceId = std::nullopt;
    std::optional<std::string> sourceRelicId = std::nullopt;

    std::uint32_t unitId = 0;
    std::optional<std::uint32_t> targetId = std::nullopt;
    std::uint64_t cardInstanceId = 0;
    std::string text;
    std::uint64_t count = 0;
    int v1 = 0;
    int v2 = 0;
    int v3 = 0;
    std::optional<EnemyIntentView> intent = std::nullopt;
};

// Sanitized per-seat snapshot encoded as single-line compact JSON in Snapshot::battleView.
struct View {
    int version = protocolVersion;
    RulesView rules;
    std::uint32_t round = 0;
    std::uint64_t battleRevision = 0;
    Phase phase = Phase::NotStarted;
    Outcome outcome = Outcome::Undecided;
    std::uint32_t viewerPlayerId = 0;
    std::vector<PlayerView> players;
    std::vector<EnemyView> enemies;
    std::uint64_t latestEventSequence = 0;
    std::vector<EventView> recentEvents;
};

// Wire commands:
//   "end"
//   "play <cardInstanceId>"
//   "play <cardInstanceId> <targetEntityId>"
// Returns empty string on invalid command.
std::string encodeCommand(const Command& command);
bool decodeCommand(const std::string& wire, Command& out);

// Encodes View as single-line compact JSON guaranteed free of raw \n/\r/\0.
// If the payload exceeds maxBytes, oldest entries in recentEvents are trimmed
// automatically until the payload fits. Returns empty string if it still cannot fit.
std::string encodeView(const View& view, std::size_t maxBytes = maxPayloadBytes);
bool decodeView(const std::string& wire, View& out);

}  // namespace battle_wire
}  // namespace lan
