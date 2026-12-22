#include "adventure/AdventureRun.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace adventure;
const auto data = std::make_shared<content::GameplayData>();

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

AdventureRun start(const std::string& hero = "silent", unsigned seed = 91) {
    AdventureRun run(data);
    check(run.startNewRun(hero, seed), "start");
    check(run.seed() == seed, "seed mismatch");
    return run;
}

// Simulate the battle result only. The traversal below starts a real session at
// every combat node to check enemy registration, deck, relics and starting HP.
battle::BattleState victory(int hp) {
    battle::BattleState state;
    state.players.emplace_back();
    state.players.front().unit.hp = hp;
    state.outcome = battle::BattleOutcome::Victory;
    return state;
}

void win(AdventureRun& run, int id, int hp) {
    check(run.completeBattle(id, victory(hp)) == PostBattleRoute::Reward, "win");
}

int findBossId(const AdventureRun& run) {
    for (const auto& node : run.mapNodes()) {
        if (node.kind == NodeKind::BossBattle) return node.id;
    }
    throw std::runtime_error("boss missing");
}

int findLiftSourceId(const AdventureRun& run) {
    const int boss_id = findBossId(run);
    for (const auto& node : run.mapNodes()) {
        if (node.layer == 0 &&
            std::find(node.nextNodeIds.begin(), node.nextNodeIds.end(), boss_id) !=
                node.nextNodeIds.end()) {
            return node.id;
        }
    }
    throw std::runtime_error("lift source missing");
}

std::vector<int> findNodesByKind(const AdventureRun& run, NodeKind kind) {
    std::vector<int> ids;
    for (const auto& node : run.mapNodes()) {
        if (node.kind == kind) ids.push_back(node.id);
    }
    return ids;
}

// Finds a layer-by-layer path from entrance (or current node) to target_id,
// optionally avoiding the lift shortcut.
bool findPathDfs(const AdventureRun& run, int current, int target, std::vector<int>& path) {
    path.push_back(current);
    if (current == target) return true;
    const auto* node = run.findNode(current);
    if (node) {
        for (int next : node->nextNodeIds) {
            const auto* target_node = run.findNode(next);
            if (!target_node || target_node->layer != node->layer + 1) continue;
            if (findPathDfs(run, next, target, path)) return true;
        }
    }
    path.pop_back();
    return false;
}

std::vector<int> pathFromStartTo(const AdventureRun& run, int target_id) {
    for (const auto& node : run.mapNodes()) {
        if (node.layer != 0) continue;
        std::vector<int> path;
        if (findPathDfs(run, node.id, target_id, path)) return path;
    }
    throw std::runtime_error("no path from start to target");
}

std::vector<int> pathBetween(const AdventureRun& run, int from_id, int to_id) {
    std::vector<int> path;
    if (!findPathDfs(run, from_id, to_id, path) || path.size() < 2) {
        throw std::runtime_error("no path between nodes");
    }
    path.erase(path.begin());
    return path;
}

// Advances through a non-terminal node cleanly so tests can reach any stop on a random map.
void clearStop(AdventureRun& run, int id, int battle_hp) {
    const auto* node = run.findNode(id);
    check(node != nullptr && run.canEnterNode(id), "clearStop invalid");
    if (node->isBattle()) {
        win(run, id, battle_hp);
    } else if (node->kind == NodeKind::Camp) {
        check(run.restAtCamp(id), "clearStop camp");
    } else {
        check(run.resolveEvent(id, EventChoice::Pass), "clearStop event");
    }
}

bool mapsEqual(const std::vector<MapNode>& a, const std::vector<MapNode>& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].layer != b[i].layer || a[i].title != b[i].title ||
            a[i].subtitle != b[i].subtitle || a[i].kind != b[i].kind ||
            a[i].enemyIds != b[i].enemyIds || a[i].nextNodeIds != b[i].nextNodeIds ||
            a[i].normalizedX != b[i].normalizedX) {
            return false;
        }
    }
    return true;
}

std::string mapSignature(const AdventureRun& run) {
    std::string sig;
    for (const auto& node : run.mapNodes()) {
        sig += std::to_string(node.layer) + ":" + std::to_string(static_cast<int>(node.kind)) + ":";
        for (const auto& enemy : node.enemyIds) sig += enemy + ",";
        sig += "->";
        for (int next : node.nextNodeIds) sig += std::to_string(next) + ".";
        sig += "|";
    }
    return sig;
}

void verifyPlanarAndInvariants(const AdventureRun& run) {
    const auto& nodes = run.mapNodes();
    check(nodes.size() >= 13 && nodes.size() <= 15, "unexpected map size");

    std::map<NodeKind, int> counts;
    std::set<std::string> elites;
    for (const auto& node : nodes) {
        ++counts[node.kind];
        if (node.kind == NodeKind::EliteBattle) {
            check(node.enemyIds.size() == 1, "elite lineup");
            elites.insert(node.enemyIds.front());
        }
        // Check no adjacent Elite->Elite, Camp->Camp, or Event->Event edges.
        for (int next : node.nextNodeIds) {
            const auto* target = run.findNode(next);
            check(target != nullptr, "dangling edge");
            if (target->layer == node.layer + 1) {
                if (node.kind == NodeKind::EliteBattle) {
                    check(target->kind != NodeKind::EliteBattle, "consecutive elites");
                }
                if (!node.isBattle()) {
                    check(target->isBattle(), "consecutive non-battle stops");
                }
            }
        }
    }

    check(counts[NodeKind::EliteBattle] == 2 && elites.size() == 2, "elite variety");
    check(counts[NodeKind::Camp] == 2, "camp count");
    check(counts[NodeKind::Event] == 2, "event count");
    check(counts[NodeKind::BossBattle] == 1, "boss count");

    // Verify zero edge crossings between every adjacent pair of layers.
    for (int layer = 0; layer + 1 < AdventureRun::kLayerCount; ++layer) {
        std::vector<const MapNode*> left;
        for (const auto& node : nodes) {
            if (node.layer == layer) left.push_back(&node);
        }
        for (std::size_t i = 0; i < left.size(); ++i) {
            for (std::size_t j = i + 1; j < left.size(); ++j) {
                const auto* u1 = left[i]->normalizedX < left[j]->normalizedX ? left[i] : left[j];
                const auto* u2 = left[i]->normalizedX < left[j]->normalizedX ? left[j] : left[i];
                for (int next1 : u1->nextNodeIds) {
                    const auto* v1 = run.findNode(next1);
                    if (!v1 || v1->layer != layer + 1) continue;
                    for (int next2 : u2->nextNodeIds) {
                        const auto* v2 = run.findNode(next2);
                        if (!v2 || v2->layer != layer + 1) continue;
                        check(v1->normalizedX <= v2->normalizedX, "edge crossing detected");
                    }
                }
            }
        }
    }
}

struct Routes {
    std::set<int> visited;
    int regular = 0;
    int shortcuts = 0;
};

void traverse(AdventureRun run, int id, int fights, int lift_source, int boss_id, Routes& routes) {
    const auto* node = run.findNode(id);
    check(node && run.canEnterNode(id), "unreachable edge");
    routes.visited.insert(id);
    const auto config = run.buildBattleConfig(id);
    if (node->isBattle()) {
        ++fights;
        check(config && !config->enemies.empty(), "missing encounter");
        const auto& player = config->players.front();
        check(player.initialHp == run.currentHp() && player.deck == run.deck() &&
                  player.relics == run.relics(),
              "lost run state");
        ui::LocalBattleSession session(data, *config);
        check(session.startupStatus().succeeded(), "unregistered content");
        const auto result = run.completeBattle(id, victory(std::max(15, run.currentHp() - 3)));
        if (node->kind == NodeKind::BossBattle) {
            check(node->nextNodeIds.empty() && result == PostBattleRoute::VictoryResult &&
                      run.isFinished() && run.isVictory(),
                  "missing victory");
            if (fights == 2 && run.clearedNodes().size() == 2) {
                check(run.clearedNodes() == std::set<int>{lift_source, boss_id},
                      "unexpected shortcut");
                ++routes.shortcuts;
            } else {
                check(fights >= 4 && fights <= 6 &&
                          run.clearedNodes().size() == AdventureRun::kLayerCount,
                      "route length");
                ++routes.regular;
            }
            return;
        }
        const auto loot = run.generateRewardOffer(id);
        check(result == PostBattleRoute::Reward && loot.cardChoices.size() == 3 &&
                  run.claimRewardCard(loot.cardChoices.front()),
              "card reward");
        check(loot.relicReward.has_value() == (node->kind == NodeKind::EliteBattle),
              "elite reward");
        if (loot.relicReward) check(run.claimRewardRelic(*loot.relicReward), "duplicate relic");
    } else {
        check(!config && run.generateRewardOffer(id).cardChoices.empty(), "nonbattle loot");
        check(run.completeBattle(id, victory(1)) == PostBattleRoute::Invalid, "bypassed choice");
        if (node->kind == NodeKind::Camp) {
            check(run.restAtCamp(id), "camp");
        } else {
            check(run.resolveEvent(id, EventChoice::TakeReward), "event");
        }
    }
    check(!run.canEnterNode(id) && !node->nextNodeIds.empty(), "dead end or replay");
    const auto& edges = node->nextNodeIds;
    for (const auto& other : run.mapNodes()) {
        const bool linked = std::find(edges.begin(), edges.end(), other.id) != edges.end();
        check(run.canEnterNode(other.id) == linked, "incorrect branch");
    }
    for (const int next : node->nextNodeIds) {
        const auto* target = run.findNode(next);
        check(target && (target->layer == node->layer + 1 || (id == lift_source && next == boss_id)),
              "invalid edge");
        traverse(run, next, fights, lift_source, boss_id, routes);
    }
}

void allRoutes() {
    for (unsigned seed : {91u, 1001u, 2026u, 77777u}) {
        for (const auto& hero : data->characters()) {
            const auto run = start(hero.id, seed);
            verifyPlanarAndInvariants(run);
            const int lift_source = findLiftSourceId(run);
            const int boss_id = findBossId(run);
            Routes routes;
            for (const auto& node : run.mapNodes()) {
                check(run.canEnterNode(node.id) == (node.layer == 0), "entrances");
                if (run.canEnterNode(node.id)) {
                    traverse(run, node.id, 0, lift_source, boss_id, routes);
                }
            }
            check(routes.visited.size() == run.mapNodes().size(), "orphan node on map");
            check(routes.regular >= 4 && routes.shortcuts == 1, "route count");
        }
    }
    std::cout << "Multi-seed full route traversals and planar invariants passed\n";
}

void randomRoutesAndSeedReplay() {
    // 1. Seed parsing & random seed generation
    check(AdventureRun::parseSeed("0") == std::optional<std::uint32_t>(0u), "parse 0");
    check(AdventureRun::parseSeed("  1001  ") == std::optional<std::uint32_t>(1001u), "parse trim");
    check(AdventureRun::parseSeed("4294967295") ==
              std::optional<std::uint32_t>(std::numeric_limits<std::uint32_t>::max()),
          "parse max");
    check(!AdventureRun::parseSeed("").has_value(), "parse empty");
    check(!AdventureRun::parseSeed("   ").has_value(), "parse whitespace");
    check(!AdventureRun::parseSeed("4294967296").has_value(), "parse overflow");
    check(!AdventureRun::parseSeed("-42").has_value(), "parse negative");
    check(!AdventureRun::parseSeed("12a3").has_value(), "parse alpha");

    for (unsigned exclude : {100000u, 555555u, 999999u}) {
        const auto generated = AdventureRun::generateRandomSeed(exclude);
        check(generated >= 100000u && generated <= 999999u && generated != exclude,
              "random seed range or exclude");
    }

    // 2. Diversity across 32 seeds
    std::set<std::string> signatures;
    std::set<std::size_t> node_counts;
    for (unsigned seed = 100; seed < 132; ++seed) {
        const auto run = start("ironclad", seed);
        verifyPlanarAndInvariants(run);
        signatures.insert(mapSignature(run));
        node_counts.insert(run.mapNodes().size());
    }
    check(signatures.size() >= 24, "maps not sufficiently varied across seeds");
    check(node_counts.size() >= 2, "layer sizes never varied");

    // 3. Exact determinism & replayRun()
    auto run_a = start("silent", 202612u);
    auto run_b = start("silent", 202612u);
    check(mapsEqual(run_a.mapNodes(), run_b.mapNodes()), "same seed produced different maps");

    const int first_node = run_a.mapNodes().front().id;
    const auto cfg_a = run_a.buildBattleConfig(first_node).value();
    const auto cfg_b = run_b.buildBattleConfig(first_node).value();
    check(cfg_a.randomSeed == cfg_b.randomSeed && cfg_a.enemies.size() == cfg_b.enemies.size(),
          "battle config not deterministic");
    const auto reward_a = run_a.generateRewardOffer(first_node);
    const auto reward_b = run_b.generateRewardOffer(first_node);
    check(reward_a.cardChoices == reward_b.cardChoices, "rewards not deterministic");

    // Advance run_a, then replayRun() and verify everything resets and matches run_b.
    win(run_a, first_node, 40);
    check(run_a.claimRewardCard(reward_a.cardChoices.front()), "claim before replay");
    check(run_a.replayRun(), "replayRun failed");
    check(run_a.seed() == 202612u && run_a.currentHp() == run_a.maxHp() &&
              run_a.clearedNodes().empty() && run_a.addedCards().empty() &&
              mapsEqual(run_a.mapNodes(), run_b.mapNodes()),
          "replayRun state mismatch");
    check(run_a.generateRewardOffer(first_node).cardChoices == reward_a.cardChoices,
          "replayRun reward mismatch");

    // Verify restartRun with a different seed changes the map.
    bool changed = false;
    for (unsigned alt = 300001u; alt < 300010u; ++alt) {
        check(run_a.restartRun(alt), "restartRun alt");
        check(run_a.seed() == alt, "restartRun seed");
        if (!mapsEqual(run_a.mapNodes(), run_b.mapNodes())) {
            changed = true;
            break;
        }
    }
    check(changed, "different seeds never changed map");
    std::cout << "Random route diversity and seed replay checks passed\n";
}

// Finds a seed where camp1 (layer 2) has a path through a battle node to camp2 (layer 4).
struct TwoCampRoute {
    unsigned seed = 0;
    std::vector<int> prefix_to_camp1;
    int camp1 = -1;
    int mid_battle = -1;
    int camp2 = -1;
    int boss = -1;
};

TwoCampRoute findTwoCampRoute(const std::string& hero) {
    for (unsigned seed = 1; seed < 200; ++seed) {
        const auto run = start(hero, seed);
        const auto camps = findNodesByKind(run, NodeKind::Camp);
        if (camps.size() != 2) continue;
        const int c1 = run.findNode(camps[0])->layer < run.findNode(camps[1])->layer ? camps[0] : camps[1];
        const int c2 = c1 == camps[0] ? camps[1] : camps[0];
        for (int mid : run.findNode(c1)->nextNodeIds) {
            const auto* mid_node = run.findNode(mid);
            if (!mid_node || !mid_node->isBattle()) continue;
            if (std::find(mid_node->nextNodeIds.begin(), mid_node->nextNodeIds.end(), c2) !=
                mid_node->nextNodeIds.end()) {
                auto prefix = pathFromStartTo(run, c1);
                prefix.pop_back();
                return {seed, prefix, c1, mid, c2, findBossId(run)};
            }
        }
    }
    throw std::runtime_error("no two-camp route found");
}

void camps() {
    for (const auto& hero : data->characters()) {
        const auto route = findTwoCampRoute(hero.id);
        auto run = start(hero.id, route.seed);
        check(!run.restAtCamp(route.camp1) && !run.removeCardAtCamp(route.camp1, 0), "early camp");
        for (int id : route.prefix_to_camp1) clearStop(run, id, 25);

        auto rest = run;
        check(rest.restAtCamp(route.camp1) && rest.currentHp() == 25 + hero.maxHp * 30 / 100 &&
                  !rest.removeCardAtCamp(route.camp1, 0) && !rest.restAtCamp(route.camp1),
              "mutually exclusive");
        win(rest, route.mid_battle, hero.maxHp - 2);
        check(rest.campRecovery() == 2 && rest.restAtCamp(route.camp2) &&
                  rest.currentHp() == hero.maxHp,
              "overheal");

        auto deck = run.deck();
        check(!run.removeCardAtCamp(route.camp1, deck.size()) && run.deck() == deck,
              "bad card index");
        deck.erase(deck.begin() + 1);
        check(run.removeCardAtCamp(route.camp1, 1) && run.currentHp() == 25 &&
                  run.deck() == deck && !run.restAtCamp(route.camp1),
              "duplicate card removal");
        win(run, route.mid_battle, 20);
        const auto reward = run.generateRewardOffer(route.mid_battle).cardChoices.front();
        check(run.claimRewardCard(reward) &&
                  run.removeCardAtCamp(route.camp2, run.deck().size() - 1) &&
                  run.removedCards().back() == reward,
              "reward card removal");
        check(run.buildBattleConfig(route.boss).value().players.front().deck == deck, "boss deck");
        check(run.restartRun(7) && run.deck() == hero.startingDeck() &&
                  run.removedCards().empty() && run.addedCards().empty() &&
                  run.clearedNodes().empty(),
              "camp reset");
    }
}

battle::CardInstanceId drawUntilInHand(ui::LocalBattleSession& session, const std::string& id) {
    for (int turn = 0; turn < 3; ++turn) {
        for (const auto& card : session.getState().players.front().hand) {
            if (card.definitionId == id) return card.id;
        }
        check(session.submitCommand({1, battle::EndTurn{}}).succeeded(), "end turn to draw upgrade");
    }
    throw std::runtime_error("upgraded card missing from battle");
}

void campUpgrades() {
    for (const auto& hero : data->characters()) {
        const auto route = findTwoCampRoute(hero.id);
        auto run = start(hero.id, route.seed);
        check(!run.previewCampUpgrade(route.camp1, 1) && !run.upgradeCardAtCamp(route.camp1, 1),
              "early upgrade");
        for (int id : route.prefix_to_camp1) clearStop(run, id, 54);
        const auto original = run.deck();
        check(!run.upgradeCardAtCamp(route.camp1, original.size()) &&
                  !run.upgradeCardAtCamp(route.camp2, 1),
              "invalid index or unreachable camp");
        const auto* plus = run.previewCampUpgrade(route.camp1, 1);
        check(plus && plus->id == "strike+" && run.previewCampUpgrade(route.camp1, 1) == plus &&
                  run.deck() == original && run.upgradedCards().empty() &&
                  run.canEnterNode(route.camp1),
              "preview changed the run");
        auto cancelled = run;
        check(cancelled.restAtCamp(route.camp1) && !cancelled.upgradeCardAtCamp(route.camp1, 1),
              "rest after preview");
        check(run.upgradeCardAtCamp(route.camp1, 1), "first camp upgrade");
        auto expected = original;
        expected[1] = "strike+";
        check(run.deck() == expected && run.currentHp() == 54 && run.addedCards().empty() &&
                  run.removedCards().empty() &&
                  run.upgradedCards() == std::vector<std::string>{"strike+"},
              "upgrade changed other copies, HP, or reward history");
        check(!run.upgradeCardAtCamp(route.camp1, 0) && !run.restAtCamp(route.camp1) &&
                  !run.removeCardAtCamp(route.camp1, 0) &&
                  !run.upgradeCardAtCamp(route.mid_battle, 0),
              "repeated camp or upgrade at battle node");

        const auto config = run.buildBattleConfig(route.mid_battle);
        check(config && config->players.front().deck == expected, "lost upgrade after camp");
        ui::LocalBattleSession session(data, *config);
        check(session.startupStatus().succeeded(), "upgraded deck failed to load");
        const auto strike = drawUntilInHand(session, "strike+");
        const auto enemy = session.getState().enemies.front().unit;
        check(session.submitCommand({1, battle::PlayCard{strike, enemy.id}}).succeeded() &&
                  session.getState().enemies.front().unit.hp == enemy.hp - 9,
              "upgraded strike damage");

        win(run, route.mid_battle, 40);
        check(!run.previewCampUpgrade(route.camp2, 1) && !run.upgradeCardAtCamp(route.camp2, 1) &&
                  run.canEnterNode(route.camp2) && run.deck() == expected,
              "upgraded the same copy twice");
        auto removal = run;
        check(removal.removeCardAtCamp(route.camp2, 1) &&
                  removal.removedCards().back() == "strike+" &&
                  !removal.upgradeCardAtCamp(route.camp2, 0),
              "remove upgraded copy");
        check(run.upgradeCardAtCamp(route.camp2, 0), "upgrade a different copy at second camp");
        expected[0] = "strike+";
        check(run.buildBattleConfig(route.boss).value().players.front().deck == expected &&
                  run.upgradedCards().size() == 2,
              "boss deck missing upgrades");
        check(run.restartRun(7) && run.deck() == original && run.upgradedCards().empty(),
              "upgrade leaked into next run");
    }

    // Barricade's text stays the same. Its upgrade must actually reduce the cost.
    const auto route = findTwoCampRoute("ironclad");
    auto run = start("ironclad", route.seed);
    clearStop(run, route.prefix_to_camp1.front(), 63);
    check(run.claimRewardCard("barricade"), "reward setup");
    for (std::size_t i = 1; i < route.prefix_to_camp1.size(); ++i) {
        clearStop(run, route.prefix_to_camp1[i], 56);
    }
    check(run.restAtCamp(route.camp1), "first camp rest");
    win(run, route.mid_battle, 52);
    const auto index = run.deck().size() - 1;
    const auto* upgrade = run.previewCampUpgrade(route.camp2, index);
    check(upgrade && upgrade->cost == 2 && run.upgradeCardAtCamp(route.camp2, index) &&
              run.addedCards().back() == "barricade",
          "reward cost preview or history");
    ui::LocalBattleSession boss(data, run.buildBattleConfig(route.boss).value());
    check(boss.startupStatus().succeeded(), "boss with upgraded reward");
    const auto card = drawUntilInHand(boss, "barricade+");
    check(boss.submitCommand({1, battle::PlayCard{card, std::nullopt}}).succeeded() &&
              boss.getState().players.front().energy == 1 &&
              boss.getState().players.front().unit.barricade,
          "upgraded reward cost or effect");
}

void events() {
    std::set<EventKind> first_events;
    int two_event_seeds = 0;
    for (unsigned seed = 1; seed <= 40; ++seed) {
        auto run = start("silent", seed);
        const auto evs = findNodesByKind(run, NodeKind::Event);
        check(evs.size() == 2, "event count");
        const int ev1 = run.findNode(evs[0])->layer < run.findNode(evs[1])->layer ? evs[0] : evs[1];
        const int ev2 = ev1 == evs[0] ? evs[1] : evs[0];

        auto prefix1 = pathFromStartTo(run, ev1);
        prefix1.pop_back();
        check(prefix1.size() == 1, "layer 1 event prefix");
        const int entry = prefix1.front();

        check(!run.eventOffer(ev1) && !run.resolveEvent(ev1, EventChoice::Pass), "early event");
        win(run, entry, 50);
        const auto first = run.eventOffer(ev1).value();
        first_events.insert(first.kind);

        // Check if a path exists from ev1 to ev2 on this seed (to test both events in one run).
        std::vector<int> bridge;
        bool has_bridge = false;
        try {
            bridge = pathBetween(run, ev1, ev2);
            bridge.pop_back();  // exclude ev2
            has_bridge = true;
        } catch (...) {
        }

        const std::vector<int> to_visit = has_bridge ? std::vector<int>{ev1, ev2}
                                                     : std::vector<int>{ev1};
        if (has_bridge) ++two_event_seeds;

        for (int id : to_visit) {
            const auto offer = run.eventOffer(id).value();
            check((offer.kind == first.kind) == (id == ev1), "repeated event");
            check(run.eventOffer(id).value().rewardId == offer.rewardId, "rerolled preview");
            const auto hp = run.currentHp();
            auto pass = run;
            check(pass.resolveEvent(id, EventChoice::Pass) &&
                      pass.currentHp() == hp + (offer.kind == EventKind::Archive ? 10 : 0) &&
                      pass.deck() == run.deck() && pass.relics() == run.relics(),
                  "pass");
            check(run.resolveEvent(id, EventChoice::TakeReward) && !run.eventOffer(id) &&
                      !run.resolveEvent(id, EventChoice::Pass),
                  "repeat claim");
            if (offer.kind == EventKind::Altar) {
                check(run.currentHp() == hp - 8 && run.relics().back() == offer.rewardId,
                      "altar payment");
            } else {
                check(run.currentHp() == hp && run.deck().back() == offer.rewardId &&
                          data->findCard(offer.rewardId)->rarity == content::CardRarity::Rare,
                      "archive reward");
            }
            if (id == ev1 && has_bridge) {
                for (int mid : bridge) clearStop(run, mid, 30);
            }
        }

        check(run.replayRun() && run.relics().size() == 1 && run.currentHp() == 70, "reset");
        win(run, entry, 8);
        if (first.kind == EventKind::Altar) {
            check(!run.resolveEvent(ev1, EventChoice::TakeReward) && run.currentHp() == 8 &&
                      run.relics().size() == 1 && run.resolveEvent(ev1, EventChoice::Pass),
                  "lethal sacrifice");
            run.replayRun();
            win(run, entry, 9);
            auto last_hp = run;
            check(last_hp.resolveEvent(ev1, EventChoice::TakeReward) && last_hp.currentHp() == 1,
                  "minimum surviving HP");
            for (int next : last_hp.findNode(ev1)->nextNodeIds) {
                if (last_hp.findNode(next)->isBattle()) {
                    check(last_hp.buildBattleConfig(next).value().players.front().initialHp == 1,
                          "1 hp carried into battle");
                }
            }
            for (const auto& id : data->availableRelics(run.relics())) {
                check(run.claimRewardRelic(id), "fill relic slots");
            }
            check(run.eventOffer(ev1).value().rewardId.empty() &&
                      !run.resolveEvent(ev1, EventChoice::TakeReward) && run.currentHp() == 9 &&
                      run.resolveEvent(ev1, EventChoice::Pass),
                  "empty relic pool");
        } else {
            run.replayRun();
            win(run, entry, 69);
            check(run.eventOffer(ev1).value().recoveryOnPass == 1 &&
                      run.resolveEvent(ev1, EventChoice::Pass) && run.currentHp() == 70,
                  "archive overheal");
        }
    }
    check(first_events.size() == 2 && two_event_seeds > 0, "fixed event order");
}

void interruptedRun() {
    auto run = start("silent", 91);
    const int lift_source = findLiftSourceId(run);
    const int boss_id = findBossId(run);
    int non_lift_entry = -1;
    for (const auto& node : run.mapNodes()) {
        if (node.layer == 0 && node.id != lift_source) {
            non_lift_entry = node.id;
            break;
        }
    }
    check(non_lift_entry >= 0, "non-lift entry");
    win(run, non_lift_entry, 47);

    auto state = victory(5);
    check(run.completeBattle(boss_id, state) == PostBattleRoute::Invalid, "unauthorized lift");

    int next_battle = -1;
    for (int id : run.findNode(non_lift_entry)->nextNodeIds) {
        if (run.findNode(id)->isBattle()) {
            next_battle = id;
            break;
        }
    }
    check(next_battle >= 0, "next battle");
    state.outcome = battle::BattleOutcome::Undecided;
    check(run.completeBattle(next_battle, state) == PostBattleRoute::Invalid &&
              run.currentHp() == 47 && run.currentNodeId() == non_lift_entry,
          "unfinished battle advanced the route");
    state.outcome = battle::BattleOutcome::Defeat;
    state.players.front().unit.hp = 0;
    const auto camps = findNodesByKind(run, NodeKind::Camp);
    check(run.completeBattle(next_battle, state) == PostBattleRoute::DefeatResult &&
              run.isFinished() && !run.isVictory() && !run.canEnterNode(boss_id) &&
              !run.restAtCamp(camps.front()),
          "play after defeat");
    check(run.restartRun(1) && !run.isFinished() && run.currentHp() == run.maxHp() &&
              run.currentNodeId() == -1 && run.canEnterNode(run.mapNodes().front().id),
          "defeat restart");
}

}  // namespace

int main() {
    try {
        allRoutes();
        randomRoutesAndSeedReplay();
        camps();
        campUpgrades();
        events();
        interruptedRun();
        std::cout << "Camp, upgrade, event, defeat, random route and seed replay checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
