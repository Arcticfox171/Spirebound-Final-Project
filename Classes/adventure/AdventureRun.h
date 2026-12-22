#pragma once

#include "adventure/AdventureTypes.h"
#include "battle/BattleConfig.h"
#include "battle/BattleState.h"
#include "content/GameplayData.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace adventure {

// Manages single-player Chapter 1 progression: selected hero, persistent HP,
// evolving deck, equipped relics, and seed-driven branching map traversal.
class AdventureRun {
public:
    static constexpr int kLayerCount = 6;
    static constexpr std::uint32_t kDefaultSeed = 1001;

    explicit AdventureRun(std::shared_ptr<const content::GameplayData> data);

    bool startNewRun(const std::string& character_id, std::uint32_t base_seed);
    bool restartRun(std::uint32_t new_seed);
    bool replayRun();

    [[nodiscard]] static std::optional<std::uint32_t> parseSeed(const std::string& text);
    [[nodiscard]] static std::uint32_t generateRandomSeed(
        std::optional<std::uint32_t> exclude = std::nullopt);

    [[nodiscard]] const std::shared_ptr<const content::GameplayData>& data() const noexcept {
        return data_;
    }

    [[nodiscard]] std::uint32_t seed() const noexcept { return base_seed_; }

    [[nodiscard]] const std::string& chapterTitle() const noexcept { return chapter_title_; }
    [[nodiscard]] const std::string& characterId() const noexcept { return character_id_; }
    [[nodiscard]] int currentHp() const noexcept { return current_hp_; }
    [[nodiscard]] int maxHp() const noexcept { return max_hp_; }
    [[nodiscard]] int blockRetainPercent() const noexcept { return block_retain_percent_; }

    [[nodiscard]] const std::vector<std::string>& deck() const noexcept { return deck_; }
    [[nodiscard]] const std::vector<std::string>& addedCards() const noexcept {
        return added_cards_;
    }
    [[nodiscard]] const std::vector<std::string>& removedCards() const noexcept {
        return removed_cards_;
    }
    [[nodiscard]] const std::vector<std::string>& upgradedCards() const noexcept {
        return upgraded_cards_;
    }
    [[nodiscard]] const std::vector<std::string>& relics() const noexcept { return relics_; }
    [[nodiscard]] const std::vector<MapNode>& mapNodes() const noexcept { return nodes_; }

    [[nodiscard]] int currentNodeId() const noexcept { return current_node_id_; }
    [[nodiscard]] const std::set<int>& clearedNodes() const noexcept { return cleared_nodes_; }
    [[nodiscard]] bool isNodeCleared(int node_id) const;
    [[nodiscard]] bool canEnterNode(int node_id) const;
    [[nodiscard]] const MapNode* findNode(int node_id) const;

    [[nodiscard]] bool isFinished() const noexcept { return finished_; }
    [[nodiscard]] bool isVictory() const noexcept { return victory_; }

    // Previews never advance the route. Only a successful choice consumes a stop.
    [[nodiscard]] int campRecovery() const noexcept;
    bool restAtCamp(int node_id);
    bool removeCardAtCamp(int node_id, std::size_t deck_index);
    [[nodiscard]] const content::CardSpec* previewCampUpgrade(int node_id,
                                                             std::size_t deck_index) const;
    bool upgradeCardAtCamp(int node_id, std::size_t deck_index);
    [[nodiscard]] std::optional<EventOffer> eventOffer(int node_id) const;
    bool resolveEvent(int node_id, EventChoice choice);

    // Builds the BattleConfig for entering the specified reachable map node.
    [[nodiscard]] std::optional<battle::BattleConfig> buildBattleConfig(int node_id) const;

    // Applies battle outcome to run state (HP, cleared node, victory/defeat).
    PostBattleRoute completeBattle(int node_id, const battle::BattleState& final_state);

    // Generates up to 3 reward cards (and an optional relic for elite battles).
    [[nodiscard]] RewardOffer generateRewardOffer(int node_id) const;

    // Persists chosen post-battle rewards into the run for subsequent fights.
    bool claimRewardCard(const std::string& card_id);
    bool claimRewardRelic(const std::string& relic_id);

private:
    void buildChapterMap(std::uint32_t seed);
    bool canVisit(int node_id, NodeKind kind) const;
    void clearNode(int node_id);

    std::shared_ptr<const content::GameplayData> data_;
    std::string chapter_title_ = "第一章 · 灰烬尖塔";
    std::string character_id_;
    int current_hp_ = 0;
    int max_hp_ = 0;
    int block_retain_percent_ = 0;
    std::vector<std::string> deck_;
    std::vector<std::string> added_cards_;
    std::vector<std::string> removed_cards_;
    std::vector<std::string> upgraded_cards_;
    std::vector<std::string> relics_;

    std::vector<MapNode> nodes_;
    int first_event_node_id_ = -1;
    int current_node_id_ = -1;  // -1 indicates chapter entrance (before Layer 0).
    std::set<int> cleared_nodes_;
    std::uint32_t base_seed_ = kDefaultSeed;
    bool finished_ = false;
    bool victory_ = false;
};

}  // namespace adventure
