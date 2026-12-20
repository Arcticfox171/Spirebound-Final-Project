#pragma once

#include <optional>
#include <string>
#include <vector>

namespace adventure {

enum class NodeKind {
    NormalBattle,
    EliteBattle,
    BossBattle
};

enum class PostBattleRoute {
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
    float normalizedX = 0.5f;  // [0, 1] layout position inside map canvas.
    float normalizedY = 0.5f;  // [0, 1] layout position inside map canvas.
};

struct RewardOffer {
    int sourceNodeId = -1;
    std::vector<std::string> cardChoices;
    std::optional<std::string> relicReward = std::nullopt;
};

}  // namespace adventure
