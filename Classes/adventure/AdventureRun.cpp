#include "adventure/AdventureRun.h"

#include <algorithm>
#include <random>
#include <utility>

namespace adventure {
namespace {
constexpr int kFirstEventId = 7;
}  // namespace

AdventureRun::AdventureRun(std::shared_ptr<const content::GameplayData> data)
    : data_(std::move(data)) {
    buildChapterMap();
}

void AdventureRun::buildChapterMap() {
    // Preserve the original encounter IDs: they also determine combat and reward seeds.
    // The lift from Spore Path to the summit is the only edge that skips floors.
    nodes_ = {
        {0, 0, "噬骨通道", "普通 · 大颚虫", NodeKind::NormalBattle,
         {"jaw_worm"}, {5, 6}, 0.34f},
        {1, 0, "孢子林径", "普通 · 真菌兽 · 通往升降梯", NodeKind::NormalBattle,
         {"fungi_beast"}, {6, 7, 4}, 0.66f},

        {5, 1, "赤苔石阶", "普通 · 红虱虫与绿虱虫", NodeKind::NormalBattle,
         {"red_louse", "green_louse"}, {8, 9}, 0.21f},
        {6, 1, "窃火暗巷", "普通 · 卑鄙地精与绿虱虫", NodeKind::NormalBattle,
         {"sneaky_gremlin", "green_louse"}, {9}, 0.50f},
        {kFirstEventId, 1, "风蚀回廊", "随机事件", NodeKind::Event, {}, {3}, 0.78f},

        {8, 2, "骸骨矿坑", "普通 · 大颚虫与红虱虫", NodeKind::NormalBattle,
         {"jaw_worm", "red_louse"}, {2}, 0.24f},
        {9, 2, "避风火塘", "营地 · 休息、锻造或移除", NodeKind::Camp, {}, {2, 11}, 0.47f},
        {3, 2, "菌影裂隙", "普通 · 真菌兽与红虱虫", NodeKind::NormalBattle,
         {"fungi_beast", "red_louse"}, {11, 10}, 0.74f},

        {2, 3, "铁甲巢穴", "精英 · 地精大块头 · 遗物", NodeKind::EliteBattle,
         {"gremlin_nob"}, {12}, 0.21f},
        {11, 3, "鸣钟哨塔", "精英 · 哨卫 · 遗物", NodeKind::EliteBattle,
         {"sentry"}, {12, 13}, 0.50f},
        {10, 3, "埋灰密室", "随机事件", NodeKind::Event, {}, {13}, 0.78f},

        {12, 4, "余烬营地", "营地 · 休息、锻造或移除", NodeKind::Camp, {}, {4}, 0.34f},
        {13, 4, "烬门伏兵", "普通 · 真菌兽与卑鄙地精", NodeKind::NormalBattle,
         {"fungi_beast", "sneaky_gremlin"}, {4}, 0.66f},

        {4, 5, "尖塔核心", "首领 · 守护者", NodeKind::BossBattle, {"guardian"}, {}, 0.50f}
    };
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
    removed_cards_.clear();
    upgraded_cards_.clear();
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

bool AdventureRun::canVisit(int node_id, NodeKind kind) const {
    const auto* node = findNode(node_id);
    return node && node->kind == kind && canEnterNode(node_id);
}

void AdventureRun::clearNode(int node_id) {
    cleared_nodes_.insert(node_id);
    current_node_id_ = node_id;
}

int AdventureRun::campRecovery() const noexcept {
    return std::min(max_hp_ - current_hp_, max_hp_ * 30 / 100);
}

bool AdventureRun::restAtCamp(int node_id) {
    if (!canVisit(node_id, NodeKind::Camp)) {
        return false;
    }
    // A full-health player may pass through without having to sacrifice a card.
    current_hp_ += campRecovery();
    clearNode(node_id);
    return true;
}

bool AdventureRun::removeCardAtCamp(int node_id, std::size_t deck_index) {
    if (!canVisit(node_id, NodeKind::Camp) || deck_.size() <= 1 || deck_index >= deck_.size()) {
        return false;
    }
    removed_cards_.push_back(deck_[deck_index]);
    deck_.erase(deck_.begin() + static_cast<std::ptrdiff_t>(deck_index));
    clearNode(node_id);
    return true;
}

const content::CardSpec* AdventureRun::previewCampUpgrade(int node_id,
                                                         std::size_t deck_index) const {
    if (!canVisit(node_id, NodeKind::Camp) || deck_index >= deck_.size()) {
        return nullptr;
    }
    const auto& id = deck_[deck_index];
    if (id.empty() || id.back() == '+') {
        return nullptr;
    }
    return data_->findCard(id + "+");
}

bool AdventureRun::upgradeCardAtCamp(int node_id, std::size_t deck_index) {
    const auto* upgrade = previewCampUpgrade(node_id, deck_index);
    if (!upgrade) {
        return false;
    }
    // Upgrade only the selected copy, preserving the order and size of the deck.
    deck_[deck_index] = upgrade->id;
    upgraded_cards_.push_back(upgrade->id);
    clearNode(node_id);
    return true;
}

std::optional<EventOffer> AdventureRun::eventOffer(int node_id) const {
    if (!canVisit(node_id, NodeKind::Event)) {
        return std::nullopt;
    }

    // Shuffle the two encounters once per seed, independently of battle/loot rolls.
    // Reopening a preview cannot reroll it, and a route visiting both gets one of each.
    std::mt19937 rng(base_seed_);
    const bool altar_first = (rng() & 1u) != 0;
    const bool altar = (node_id == kFirstEventId) == altar_first;
    EventOffer offer{altar ? EventKind::Altar : EventKind::Archive, {}};
    if (altar) {
        offer.hpCost = 8;
    } else {
        offer.recoveryOnPass = std::min(10, max_hp_ - current_hp_);
    }
    const auto pool = altar ? data_->availableRelics(relics_)
                            : data_->rewardCards(character_id_, content::CardRarity::Rare);
    if (!pool.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
        offer.rewardId = pool[pick(rng)];
    }
    return offer;
}

bool AdventureRun::resolveEvent(int node_id, EventChoice choice) {
    const auto offer = eventOffer(node_id);
    if (!offer) {
        return false;
    }
    if (choice == EventChoice::TakeReward) {
        if (!offer->canTake(current_hp_)) {
            return false;
        }
        const bool granted = offer->kind == EventKind::Altar
                                 ? claimRewardRelic(offer->rewardId)
                                 : claimRewardCard(offer->rewardId);
        if (!granted) {
            return false;
        }
        current_hp_ -= offer->hpCost;
    } else {
        current_hp_ += offer->recoveryOnPass;
    }
    clearNode(node_id);
    return true;
}

std::optional<battle::BattleConfig> AdventureRun::buildBattleConfig(int node_id) const {
    if (!canEnterNode(node_id)) {
        return std::nullopt;
    }
    const auto* node = findNode(node_id);
    if (node == nullptr || !node->isBattle() || node->enemyIds.empty()) {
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
    const auto* node = findNode(node_id);
    if (!node || !node->isBattle() || !canEnterNode(node_id) || final_state.players.empty() ||
        final_state.outcome == battle::BattleOutcome::Undecided) {
        return PostBattleRoute::Invalid;
    }
    current_hp_ = std::clamp(final_state.players.front().unit.hp, 0, max_hp_);

    if (final_state.outcome != battle::BattleOutcome::Victory || current_hp_ <= 0) {
        finished_ = true;
        victory_ = false;
        return PostBattleRoute::DefeatResult;
    }

    clearNode(node_id);
    if (node->kind == NodeKind::BossBattle) {
        finished_ = true;
        victory_ = true;
        return PostBattleRoute::VictoryResult;
    }

    return PostBattleRoute::Reward;
}

RewardOffer AdventureRun::generateRewardOffer(int node_id) const {
    RewardOffer offer;
    offer.sourceNodeId = node_id;
    const auto* node = findNode(node_id);
    if (!data_ || !node || !node->isBattle() || node->kind == NodeKind::BossBattle) {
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

    if (node->kind == NodeKind::EliteBattle) {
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
