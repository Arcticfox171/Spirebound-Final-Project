#pragma once

#include <optional>
#include <string>
#include <vector>

namespace adventure {

enum class NodeKind {
    NormalBattle,
    EliteBattle,
    BossBattle,
    Camp,
    Event
};

enum class PostBattleRoute {
    Invalid,
    Reward,
    VictoryResult,
    DefeatResult
};

struct MapNode {
    int id = -1;
    int layer = 0;
    std::string title;
    std::string subtitle;
    NodeKind kind = NodeKind::NormalBattle;
    std::vector<std::string> enemyIds;
    std::vector<int> nextNodeIds;
    float normalizedX = 0.5f;  // Vertical position follows layer.

    [[nodiscard]] bool isBattle() const noexcept {
        return kind == NodeKind::NormalBattle || kind == NodeKind::EliteBattle ||
               kind == NodeKind::BossBattle;
    }
};

enum class EventKind { Altar, Archive };
enum class EventChoice { TakeReward, Pass };

struct EventOffer {
    EventKind kind;
    std::string rewardId;  // Altar offers a relic, Archive offers a rare card.
    int hpCost = 0;
    int recoveryOnPass = 0;

    [[nodiscard]] bool canTake(int hp) const noexcept {
        return !rewardId.empty() && hp > hpCost;
    }
};

struct RewardOffer {
    int sourceNodeId = -1;
    std::vector<std::string> cardChoices;
    std::optional<std::string> relicReward = std::nullopt;
};

}  // namespace adventure
