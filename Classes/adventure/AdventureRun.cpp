#include "adventure/AdventureRun.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <limits>
#include <random>
#include <utility>

namespace adventure {
namespace {

struct EncounterTemplate {
    const char* title;
    const char* subtitle;
    std::vector<std::string> enemyIds;
};

// Cross-platform deterministic index sampling on top of standardized std::mt19937,
// ensuring identical seeds reproduce identical maps and rewards across OS/STL builds.
std::size_t nextIndex(std::mt19937& rng, std::size_t bound) {
    if (bound <= 1) {
        return 0;
    }
    const std::uint64_t range = std::uint64_t{1} << 32;
    const std::uint64_t limit = range - (range % static_cast<std::uint64_t>(bound));
    std::uint32_t value = rng();
    while (static_cast<std::uint64_t>(value) >= limit) {
        value = rng();
    }
    return static_cast<std::size_t>(value % static_cast<std::uint32_t>(bound));
}

template <typename T>
void deterministicShuffle(std::vector<T>& items, std::mt19937& rng) {
    for (std::size_t i = items.size(); i > 1; --i) {
        std::swap(items[i - 1], items[nextIndex(rng, i)]);
    }
}

std::vector<float> layerSlots(int count) {
    if (count <= 1) {
        return {0.50f};
    }
    if (count == 2) {
        return {0.33f, 0.67f};
    }
    return {0.21f, 0.50f, 0.79f};
}

void addEdge(std::vector<MapNode>& nodes, int from_id, int to_id) {
    auto& next = nodes[static_cast<std::size_t>(from_id)].nextNodeIds;
    if (std::find(next.begin(), next.end(), to_id) == next.end()) {
        next.push_back(to_id);
    }
}

// Connects two adjacent layers with guaranteed full reachability and zero edge crossings:
// for any u1 < u2 with edges (u1 -> v1) and (u2 -> v2), v1 <= v2 always holds.
void connectAdjacentLayers(std::vector<MapNode>& nodes, const std::vector<int>& from,
                           const std::vector<int>& to, std::mt19937& rng) {
    const std::size_t n = from.size();
    const std::size_t m = to.size();
    if (n == 0 || m == 0) {
        return;
    }
    if (m == 1) {
        for (int from_id : from) {
            addEdge(nodes, from_id, to[0]);
        }
        return;
    }
    if (n == 2 && m == 2) {
        addEdge(nodes, from[0], to[0]);
        addEdge(nodes, from[1], to[1]);
        if (nextIndex(rng, 2) == 0) {
            addEdge(nodes, from[0], to[1]);
        } else {
            addEdge(nodes, from[1], to[0]);
        }
        return;
    }
    if (n == 2 && m == 3) {
        addEdge(nodes, from[0], to[0]);
        addEdge(nodes, from[1], to[2]);
        const std::size_t mode = nextIndex(rng, 3);
        if (mode == 0 || mode == 2) {
            addEdge(nodes, from[0], to[1]);
        }
        if (mode == 1 || mode == 2) {
            addEdge(nodes, from[1], to[1]);
        }
        return;
    }
    if (n == 3 && m == 2) {
        addEdge(nodes, from[0], to[0]);
        addEdge(nodes, from[2], to[1]);
        const std::size_t mode = nextIndex(rng, 3);
        if (mode == 0 || mode == 2) {
            addEdge(nodes, from[1], to[0]);
        }
        if (mode == 1 || mode == 2) {
            addEdge(nodes, from[1], to[1]);
        }
        return;
    }
    // n == 3 && m == 3
    addEdge(nodes, from[0], to[0]);
    addEdge(nodes, from[1], to[1]);
    addEdge(nodes, from[2], to[2]);
    std::size_t upper = nextIndex(rng, 3);
    std::size_t lower = nextIndex(rng, 3);
    if (upper == 0 && lower == 0) {
        if (nextIndex(rng, 2) == 0) {
            upper = 1 + nextIndex(rng, 2);
        } else {
            lower = 1 + nextIndex(rng, 2);
        }
    }
    if (upper == 1) {
        addEdge(nodes, from[0], to[1]);
    } else if (upper == 2) {
        addEdge(nodes, from[1], to[0]);
    }
    if (lower == 1) {
        addEdge(nodes, from[1], to[2]);
    } else if (lower == 2) {
        addEdge(nodes, from[2], to[1]);
    }
}

}  // namespace

AdventureRun::AdventureRun(std::shared_ptr<const content::GameplayData> data)
    : data_(std::move(data)) {
    buildChapterMap(base_seed_);
}

std::optional<std::uint32_t> AdventureRun::parseSeed(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    if (begin == end) {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    for (std::size_t i = begin; i < end; ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (std::isdigit(ch) == 0) {
            return std::nullopt;
        }
        value = value * 10 + static_cast<std::uint64_t>(ch - '0');
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            return std::nullopt;
        }
    }
    return static_cast<std::uint32_t>(value);
}

std::uint32_t AdventureRun::generateRandomSeed(std::optional<std::uint32_t> exclude) {
    const auto now = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    std::random_device rd;
    std::mt19937 rng(static_cast<std::uint32_t>(
        rd() ^ static_cast<std::uint32_t>(now) ^ static_cast<std::uint32_t>(now >> 32)));
    constexpr std::uint32_t kMinFriendlySeed = 100000;
    constexpr std::uint32_t kFriendlySpan = 900000;  // 100000..999999 (easy to type for replay)
    std::uint32_t candidate = kMinFriendlySeed + static_cast<std::uint32_t>(nextIndex(rng, kFriendlySpan));
    if (exclude.has_value() && candidate == *exclude) {
        candidate = kMinFriendlySeed + ((candidate - kMinFriendlySeed + 1) % kFriendlySpan);
    }
    return candidate;
}

void AdventureRun::buildChapterMap(std::uint32_t seed) {
    nodes_.clear();
    first_event_node_id_ = -1;

    std::mt19937 rng(seed ^ 0x9E3779B9u);

    const std::array<int, kLayerCount> counts = {
        2,
        2 + static_cast<int>(nextIndex(rng, 2)),
        3,
        3,
        2 + static_cast<int>(nextIndex(rng, 2)),
        1
    };

    std::array<std::vector<int>, kLayerCount> layer_ids;
    int next_id = 0;
    for (int layer = 0; layer < kLayerCount; ++layer) {
        const auto slots = layerSlots(counts[static_cast<std::size_t>(layer)]);
        for (float slot_y : slots) {
            MapNode node;
            node.id = next_id++;
            node.layer = layer;
            node.normalizedX = slot_y;
            nodes_.push_back(std::move(node));
            layer_ids[static_cast<std::size_t>(layer)].push_back(nodes_.back().id);
        }
    }

    for (int layer = 0; layer + 1 < kLayerCount; ++layer) {
        connectAdjacentLayers(nodes_, layer_ids[static_cast<std::size_t>(layer)],
                              layer_ids[static_cast<std::size_t>(layer + 1)], rng);
    }

    // Keep each node's outgoing edges ordered top-to-bottom for deterministic display and tests.
    for (auto& node : nodes_) {
        std::sort(node.nextNodeIds.begin(), node.nextNodeIds.end());
    }

    // Assign balanced node kinds per layer:
    // - Layer 0: 2 opening normal battles (bottom node also unlocks the lift shortcut to Boss).
    // - Layer 1: 1 event + remaining normal battles.
    // - Layer 2 & 3: 1 camp (Layer 2), 1 event (Layer 3), 2 elites (either both on Layer 3 or
    //   split across Layer 2 & 3 with no Elite->Elite edge), remaining normal battles.
    // - Layer 4: 1 pre-boss camp + remaining normal battles.
    // - Layer 5: Boss battle.
    // Also forbid adjacent non-battle edges (Event<->Camp) so every full route fights 4-6 battles.
    const auto hasEdge = [&](int from_id, int to_id) {
        const auto& edges = nodes_[static_cast<std::size_t>(from_id)].nextNodeIds;
        return std::find(edges.begin(), edges.end(), to_id) != edges.end();
    };

    for (int id : layer_ids[0]) {
        nodes_[static_cast<std::size_t>(id)].kind = NodeKind::NormalBattle;
    }

    int event1_id = -1;
    {
        const auto& l1 = layer_ids[1];
        const std::size_t n2 = layer_ids[2].size();
        std::vector<std::size_t> valid_event1_slots;
        for (std::size_t i = 0; i < l1.size(); ++i) {
            if (nodes_[static_cast<std::size_t>(l1[i])].nextNodeIds.size() < n2) {
                valid_event1_slots.push_back(i);
            }
        }
        const std::size_t event_slot =
            valid_event1_slots[nextIndex(rng, valid_event1_slots.size())];
        for (std::size_t i = 0; i < l1.size(); ++i) {
            nodes_[static_cast<std::size_t>(l1[i])].kind =
                (i == event_slot) ? NodeKind::Event : NodeKind::NormalBattle;
        }
        event1_id = l1[event_slot];
        first_event_node_id_ = event1_id;
    }

    int event3_id = -1;
    {
        const auto& l2 = layer_ids[2];
        const auto& l3 = layer_ids[3];
        const std::size_t n4 = layer_ids[4].size();

        std::vector<std::size_t> valid_camp2_slots;
        for (std::size_t i = 0; i < l2.size(); ++i) {
            const int id2 = l2[i];
            if (!hasEdge(event1_id, id2) &&
                nodes_[static_cast<std::size_t>(id2)].nextNodeIds.size() < l3.size()) {
                valid_camp2_slots.push_back(i);
            }
        }
        const std::size_t camp2_slot =
            valid_camp2_slots[nextIndex(rng, valid_camp2_slots.size())];
        const int camp2_id = l2[camp2_slot];

        struct SplitChoice {
            std::size_t elite2;
            std::size_t elite3;
            std::size_t event3;
        };
        std::vector<SplitChoice> split_choices;
        for (std::size_t e2 = 0; e2 < l2.size(); ++e2) {
            if (e2 == camp2_slot) continue;
            for (std::size_t e3 = 0; e3 < l3.size(); ++e3) {
                if (hasEdge(l2[e2], l3[e3])) continue;
                for (std::size_t ev3 = 0; ev3 < l3.size(); ++ev3) {
                    if (ev3 == e3) continue;
                    if (hasEdge(camp2_id, l3[ev3])) continue;
                    if (nodes_[static_cast<std::size_t>(l3[ev3])].nextNodeIds.size() >= n4) continue;
                    split_choices.push_back({e2, e3, ev3});
                }
            }
        }

        const bool split_elites = !split_choices.empty() && nextIndex(rng, 2) != 0;
        if (split_elites) {
            const auto choice = split_choices[nextIndex(rng, split_choices.size())];
            for (std::size_t i = 0; i < l2.size(); ++i) {
                nodes_[static_cast<std::size_t>(l2[i])].kind =
                    (i == camp2_slot) ? NodeKind::Camp
                                      : (i == choice.elite2 ? NodeKind::EliteBattle
                                                            : NodeKind::NormalBattle);
            }
            for (std::size_t j = 0; j < l3.size(); ++j) {
                nodes_[static_cast<std::size_t>(l3[j])].kind =
                    (j == choice.elite3) ? NodeKind::EliteBattle
                                         : (j == choice.event3 ? NodeKind::Event
                                                               : NodeKind::NormalBattle);
            }
            event3_id = l3[choice.event3];
        } else {
            for (std::size_t i = 0; i < l2.size(); ++i) {
                nodes_[static_cast<std::size_t>(l2[i])].kind =
                    (i == camp2_slot) ? NodeKind::Camp : NodeKind::NormalBattle;
            }
            std::vector<std::size_t> valid_event3_slots;
            for (std::size_t j = 0; j < l3.size(); ++j) {
                if (!hasEdge(camp2_id, l3[j]) &&
                    nodes_[static_cast<std::size_t>(l3[j])].nextNodeIds.size() < n4) {
                    valid_event3_slots.push_back(j);
                }
            }
            const std::size_t event3_slot =
                valid_event3_slots[nextIndex(rng, valid_event3_slots.size())];
            for (std::size_t j = 0; j < l3.size(); ++j) {
                nodes_[static_cast<std::size_t>(l3[j])].kind =
                    (j == event3_slot) ? NodeKind::Event : NodeKind::EliteBattle;
            }
            event3_id = l3[event3_slot];
        }
    }

    {
        const auto& l4 = layer_ids[4];
        std::vector<std::size_t> valid_camp4_slots;
        for (std::size_t i = 0; i < l4.size(); ++i) {
            if (!hasEdge(event3_id, l4[i])) {
                valid_camp4_slots.push_back(i);
            }
        }
        const std::size_t camp_slot =
            valid_camp4_slots[nextIndex(rng, valid_camp4_slots.size())];
        for (std::size_t i = 0; i < l4.size(); ++i) {
            nodes_[static_cast<std::size_t>(l4[i])].kind =
                (i == camp_slot) ? NodeKind::Camp : NodeKind::NormalBattle;
        }
    }

    const int boss_id = layer_ids[5][0];
    nodes_[static_cast<std::size_t>(boss_id)].kind = NodeKind::BossBattle;

    // Optional lift shortcut from the lower Layer-0 entrance directly to the Boss for quick demos.
    const int lift_source_id = layer_ids[0].back();
    addEdge(nodes_, lift_source_id, boss_id);

    // Populate encounters, titles, and subtitles from shuffled pools.
    std::vector<EncounterTemplate> early_normals = {
        {"噬骨通道", "普通 · 大颚虫", {"jaw_worm"}},
        {"孢子林径", "普通 · 真菌兽", {"fungi_beast"}},
        {"赤苔石阶", "普通 · 红虱虫与绿虱虫", {"red_louse", "green_louse"}},
        {"窃火暗巷", "普通 · 卑鄙地精与绿虱虫", {"sneaky_gremlin", "green_louse"}}
    };
    std::vector<EncounterTemplate> mid_normals = {
        {"赤苔石阶", "普通 · 红虱虫与绿虱虫", {"red_louse", "green_louse"}},
        {"窃火暗巷", "普通 · 卑鄙地精与绿虱虫", {"sneaky_gremlin", "green_louse"}},
        {"骸骨矿坑", "普通 · 大颚虫与红虱虫", {"jaw_worm", "red_louse"}},
        {"菌影裂隙", "普通 · 真菌兽与红虱虫", {"fungi_beast", "red_louse"}},
        {"烬门伏兵", "普通 · 真菌兽与卑鄙地精", {"fungi_beast", "sneaky_gremlin"}},
        {"断桥暗哨", "普通 · 大颚虫与卑鄙地精", {"jaw_worm", "sneaky_gremlin"}}
    };
    std::vector<EncounterTemplate> elites = {
        {"铁甲巢穴", "精英 · 地精大块头 · 遗物", {"gremlin_nob"}},
        {"鸣钟哨塔", "精英 · 哨卫 · 遗物", {"sentry"}}
    };
    std::vector<std::string> camp_titles = {"避风火塘", "余烬营地", "残壁炉台"};
    std::vector<std::string> event_titles = {"风蚀回廊", "埋灰密室", "碎碑幽径"};

    deterministicShuffle(early_normals, rng);
    deterministicShuffle(mid_normals, rng);
    deterministicShuffle(elites, rng);
    deterministicShuffle(camp_titles, rng);
    deterministicShuffle(event_titles, rng);

    std::size_t early_cursor = 0;
    std::size_t mid_cursor = 0;
    std::size_t elite_cursor = 0;
    std::size_t camp_cursor = 0;
    std::size_t event_cursor = 0;

    for (auto& node : nodes_) {
        switch (node.kind) {
            case NodeKind::NormalBattle: {
                if (node.layer == 0) {
                    const auto& spec = early_normals[early_cursor++ % early_normals.size()];
                    node.title = spec.title;
                    node.subtitle = spec.subtitle;
                    node.enemyIds = spec.enemyIds;
                    if (node.id == lift_source_id) {
                        node.subtitle += " · 通往升降梯";
                    }
                } else {
                    // Prefer an encounter that differs from immediate parent normal fights.
                    std::size_t chosen = mid_cursor % mid_normals.size();
                    for (std::size_t offset = 0; offset < mid_normals.size(); ++offset) {
                        const std::size_t idx = (mid_cursor + offset) % mid_normals.size();
                        bool repeats_parent = false;
                        for (const auto& other : nodes_) {
                            if (other.layer == node.layer - 1 &&
                                std::find(other.nextNodeIds.begin(), other.nextNodeIds.end(),
                                          node.id) != other.nextNodeIds.end() &&
                                other.enemyIds == mid_normals[idx].enemyIds) {
                                repeats_parent = true;
                                break;
                            }
                        }
                        if (!repeats_parent) {
                            chosen = idx;
                            break;
                        }
                    }
                    mid_cursor = chosen + 1;
                    const auto& spec = mid_normals[chosen];
                    node.title = spec.title;
                    node.subtitle = spec.subtitle;
                    node.enemyIds = spec.enemyIds;
                }
                break;
            }
            case NodeKind::EliteBattle: {
                const auto& spec = elites[elite_cursor++ % elites.size()];
                node.title = spec.title;
                node.subtitle = spec.subtitle;
                node.enemyIds = spec.enemyIds;
                break;
            }
            case NodeKind::Camp:
                node.title = camp_titles[camp_cursor++ % camp_titles.size()];
                node.subtitle = "营地 · 休息、锻造或移除";
                break;
            case NodeKind::Event:
                node.title = event_titles[event_cursor++ % event_titles.size()];
                node.subtitle = "随机事件";
                break;
            case NodeKind::BossBattle:
                node.title = "尖塔核心";
                node.subtitle = "首领 · 守护者";
                node.enemyIds = {"guardian"};
                break;
        }
    }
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

    base_seed_ = base_seed;
    buildChapterMap(base_seed_);
    current_node_id_ = -1;
    cleared_nodes_.clear();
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

bool AdventureRun::replayRun() {
    return restartRun(base_seed_);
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
    std::mt19937 order_rng(base_seed_ ^ 0x5A179E37u);
    const bool altar_first = (order_rng() & 1u) != 0;
    const bool altar = (node_id == first_event_node_id_) == altar_first;
    EventOffer offer{altar ? EventKind::Altar : EventKind::Archive, {}};
    if (altar) {
        offer.hpCost = 8;
    } else {
        offer.recoveryOnPass = std::min(10, max_hp_ - current_hp_);
    }
    const auto pool = altar ? data_->availableRelics(relics_)
                            : data_->rewardCards(character_id_, content::CardRarity::Rare);
    if (!pool.empty()) {
        std::mt19937 reward_rng(base_seed_ + static_cast<std::uint32_t>(node_id + 17) * 257u);
        offer.rewardId = pool[nextIndex(reward_rng, pool.size())];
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
    deterministicShuffle(pool, rng);

    constexpr std::size_t kRewardCardCount = 3;
    if (pool.size() > kRewardCardCount) {
        pool.resize(kRewardCardCount);
    }
    offer.cardChoices = std::move(pool);

    if (node->kind == NodeKind::EliteBattle) {
        const auto available_relics = data_->availableRelics(relics_);
        if (!available_relics.empty()) {
            offer.relicReward = available_relics[nextIndex(rng, available_relics.size())];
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
