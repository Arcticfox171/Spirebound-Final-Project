#include "adventure/AdventureRun.h"

#include <algorithm>
#include <numeric>
#include <random>
#include <utility>

namespace adventure {

AdventureRun::AdventureRun(std::shared_ptr<const content::GameplayData> data)
    : data_(std::move(data)) {
    buildChapterMap();
}

void AdventureRun::buildChapterMap() {
    nodes_.clear();

    // Branching Chapter 1 layout:
    // Layer 0 (Entrance choice):
    //   0: Left branch normal battle (Jaw Worm)
    //   1: Right branch normal battle (Fungi Beast)
    // Layer 1 (Mid-chapter choice; players may challenge Elite/Dual-Normal or march straight to Boss):
    //   2: Left Elite battle (Gremlin Nob -> awards a public relic)
    //   3: Right Normal battle (Fungi Beast + Red Louse)
    // Layer 2 (Final Boss):
    //   4: Spire Core Boss battle (Guardian -> phase transition block + enraged intent shift at <= 50% HP)
    nodes_.push_back(MapNode{
        0, 0, "噬骨通道", "普通战斗 · 大颚虫", NodeKind::NormalBattle,
        {"jaw_worm"}, {2, 4}, 0.27f, 0.24f});
    nodes_.push_back(MapNode{
        1, 0, "孢子林径", "普通战斗 · 真菌兽", NodeKind::NormalBattle,
        {"fungi_beast"}, {2, 3, 4}, 0.73f, 0.24f});
    nodes_.push_back(MapNode{
        2, 1, "铁甲巢穴", "精英战斗 · 地精大块头（奖遗物）", NodeKind::EliteBattle,
        {"gremlin_nob"}, {4}, 0.27f, 0.56f});
    nodes_.push_back(MapNode{
        3, 1, "菌影裂隙", "普通战斗 · 真菌兽与红虱虫", NodeKind::NormalBattle,
        {"fungi_beast", "red_louse"}, {4}, 0.73f, 0.56f});
    nodes_.push_back(MapNode{
        4, 2, "尖塔核心", "首领战 · 守护者", NodeKind::BossBattle,
        {"guardian"}, {}, 0.50f, 0.84f});
}

bool AdventureRun::startNewRun(const std::string& character_id, std::uint32_t base_seed) {
    if (!data_) {
        return false;
    }
    const auto* hero = data_->findCharacter(character_id);
    if (hero == nullptr) {
        return false;
    }

    character_id_ = hero->id;
    max_hp_ = hero->maxHp;
    current_hp_ = hero->maxHp;
    block_retain_percent_ = hero->blockRetainPercent;
    deck_ = hero->startingDeck();
    added_cards_.clear();
    relics_.clear();
    if (!hero->starterRelic.empty()) {
        relics_.push_back(hero->starterRelic);
    }

    current_node_id_ = -1;
    cleared_nodes_.clear();
    base_seed_ = base_seed;
    finished_ = false;
    victory_ = false;
    return true;
}

bool AdventureRun::restartRun(std::uint32_t new_seed) {
    if (character_id_.empty()) {
        return false;
    }
    return startNewRun(character_id_, new_seed);
}

bool AdventureRun::isNodeCleared(int node_id) const {
    return cleared_nodes_.find(node_id) != cleared_nodes_.end();
}

const MapNode* AdventureRun::findNode(int node_id) const {
    for (const auto& node : nodes_) {
        if (node.id == node_id) {
            return &node;
        }
    }
    return nullptr;
}

bool AdventureRun::canEnterNode(int node_id) const {
    if (finished_ || current_hp_ <= 0 || isNodeCleared(node_id)) {
        return false;
    }
    const auto* target = findNode(node_id);
    if (target == nullptr) {
        return false;
    }

    if (current_node_id_ < 0) {
        return target->layer == 0;
    }

    const auto* current = findNode(current_node_id_);
    if (current == nullptr) {
        return false;
    }
    return std::find(current->nextNodeIds.begin(), current->nextNodeIds.end(), node_id) !=
           current->nextNodeIds.end();
}

std::optional<battle::BattleConfig> AdventureRun::buildBattleConfig(int node_id) const {
    if (!canEnterNode(node_id)) {
        return std::nullopt;
    }
    const auto* node = findNode(node_id);
    if (node == nullptr || node->enemyIds.empty()) {
        return std::nullopt;
    }

    battle::BattleConfig config;
    config.rules.energyPerTurn = 3;
    config.rules.cardsPerTurn = 5;
    config.rules.maxHandSize = 10;

    battle::PlayerSetup player;
    player.characterId = character_id_;
    player.maxHp = max_hp_;
    player.initialHp = current_hp_;
    player.deck = deck_;
    player.relics = relics_;
    player.blockRetainPercent = block_retain_percent_;
    config.players.push_back(std::move(player));

    for (const auto& enemy_id : node->enemyIds) {
        battle::EnemySetup enemy;
        enemy.enemyId = enemy_id;
        config.enemies.push_back(std::move(enemy));
    }

    config.randomSeed = base_seed_ + static_cast<std::uint32_t>(node_id + 1) * 97u;
    return config;
}

PostBattleRoute AdventureRun::completeBattle(int node_id, const battle::BattleState& final_state) {
    if (!final_state.players.empty()) {
        current_hp_ = std::max(0, std::min(max_hp_, final_state.players.front().unit.hp));
    }

    if (final_state.outcome != battle::BattleOutcome::Victory || current_hp_ <= 0) {
        finished_ = true;
        victory_ = false;
        return PostBattleRoute::DefeatResult;
    }

    cleared_nodes_.insert(node_id);
    current_node_id_ = node_id;

    const auto* node = findNode(node_id);
    if (node != nullptr && node->kind == NodeKind::BossBattle) {
        finished_ = true;
        victory_ = true;
        return PostBattleRoute::VictoryResult;
    }

    return PostBattleRoute::Reward;
}

RewardOffer AdventureRun::generateRewardOffer(int node_id) const {
    RewardOffer offer;
    offer.sourceNodeId = node_id;
    if (!data_) {
        return offer;
    }

    auto pool = data_->rewardCards(character_id_);
    std::mt19937 rng(base_seed_ + static_cast<std::uint32_t>(node_id + 11) * 131u);
    std::shuffle(pool.begin(), pool.end(), rng);

    constexpr std::size_t kRewardCardCount = 3;
    if (pool.size() > kRewardCardCount) {
        pool.resize(kRewardCardCount);
    }
    offer.cardChoices = std::move(pool);

    const auto* node = findNode(node_id);
    if (node != nullptr && node->kind == NodeKind::EliteBattle) {
        const auto available_relics = data_->availableRelics(relics_);
        if (!available_relics.empty()) {
            std::uniform_int_distribution<std::size_t> dist(0, available_relics.size() - 1);
            offer.relicReward = available_relics[dist(rng)];
        }
    }
    return offer;
}

bool AdventureRun::claimRewardCard(const std::string& card_id) {
    if (!data_ || data_->findCard(card_id) == nullptr) {
        return false;
    }
    deck_.push_back(card_id);
    added_cards_.push_back(card_id);
    return true;
}

bool AdventureRun::claimRewardRelic(const std::string& relic_id) {
    if (!data_ || data_->findRelic(relic_id) == nullptr) {
        return false;
    }
    if (std::find(relics_.begin(), relics_.end(), relic_id) != relics_.end()) {
        return false;
    }
    relics_.push_back(relic_id);
    return true;
}

}  // namespace adventure
