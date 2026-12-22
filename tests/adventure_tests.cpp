#include "adventure/AdventureRun.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

namespace {

using namespace adventure;
const auto data = std::make_shared<content::GameplayData>();

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

AdventureRun start(const std::string& hero = "silent", unsigned seed = 91) {
    AdventureRun run(data);
    check(run.startNewRun(hero, seed), "start");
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

struct Routes {
    std::set<int> visited;
    int regular = 0;
    int shortcuts = 0;
};

void traverse(AdventureRun run, int id, int fights, Routes& routes) {
    const auto* node = run.findNode(id);
    check(node && run.canEnterNode(id), "unreachable edge");
    routes.visited.insert(id);
    const auto config = run.buildBattleConfig(id);
    if (node->isBattle()) {
        ++fights;
        check(config && !config->enemies.empty(), "missing encounter");
        const auto& player = config->players.front();
        check(player.initialHp == run.currentHp() && player.deck == run.deck() &&
                  player.relics == run.relics(), "lost run state");
        ui::LocalBattleSession session(data, *config);
        check(session.startupStatus().succeeded(), "unregistered content");
        const auto result = run.completeBattle(id, victory(run.currentHp() - 3));
        if (node->kind == NodeKind::BossBattle) {
            check(node->nextNodeIds.empty() && result == PostBattleRoute::VictoryResult &&
                      run.isFinished() && run.isVictory(), "missing victory");
            if (fights == 2) {
                check(run.clearedNodes() == std::set<int>{1, 4}, "unexpected shortcut");
                ++routes.shortcuts;
            } else {
                check((fights == 4 || fights == 5) &&
                          run.clearedNodes().size() == AdventureRun::kLayerCount, "route length");
                ++routes.regular;
            }
            return;
        }
        const auto loot = run.generateRewardOffer(id);
        check(result == PostBattleRoute::Reward && loot.cardChoices.size() == 3 &&
                  run.claimRewardCard(loot.cardChoices.front()), "card reward");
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
        check(target && (target->layer == node->layer + 1 || (id == 1 && next == 4)),
              "invalid edge");
        traverse(run, next, fights, routes);
    }
}

void allRoutes() {
    for (const auto& hero : data->characters()) {
        const auto run = start(hero.id);
        Routes routes;
        std::map<NodeKind, int> counts;
        for (const auto& node : run.mapNodes()) {
            ++counts[node.kind];
            check(run.canEnterNode(node.id) == (node.layer == 0), "entrances");
            if (run.canEnterNode(node.id)) traverse(run, node.id, 0, routes);
        }
        check(routes.visited.size() == 14 && run.mapNodes().size() == 14 &&
                  counts[NodeKind::EliteBattle] == 2 && counts[NodeKind::Camp] == 2 &&
                  counts[NodeKind::Event] == 2 && counts[NodeKind::BossBattle] == 1, "map");
        check(routes.regular == 13 && routes.shortcuts == 1, "route count");
        std::cout << hero.id << " 13 full routes and 1 lift route passed\n";
    }
}

void camps() {
    for (const auto& hero : data->characters()) {
        auto run = start(hero.id);
        check(!run.restAtCamp(9) && !run.removeCardAtCamp(9, 0), "early camp");
        win(run, 0, 30);
        win(run, 6, 25);
        auto rest = run;
        check(rest.restAtCamp(9) && rest.currentHp() == 25 + hero.maxHp * 30 / 100 &&
                  !rest.removeCardAtCamp(9, 0) && !rest.restAtCamp(9), "mutually exclusive");
        win(rest, 11, hero.maxHp - 2);
        check(rest.campRecovery() == 2 && rest.restAtCamp(12) && rest.currentHp() == hero.maxHp,
              "overheal");
        auto deck = run.deck();
        check(!run.removeCardAtCamp(9, deck.size()) && run.deck() == deck, "bad card index");
        deck.erase(deck.begin() + 1);
        check(run.removeCardAtCamp(9, 1) && run.currentHp() == 25 && run.deck() == deck &&
                  !run.restAtCamp(9), "duplicate card removal");
        win(run, 2, 20);
        const auto reward = run.generateRewardOffer(2).cardChoices.front();
        check(run.claimRewardCard(reward) && run.removeCardAtCamp(12, run.deck().size() - 1) &&
                  run.removedCards().back() == reward, "reward card removal");
        check(run.buildBattleConfig(4).value().players.front().deck == deck, "boss deck");
        check(run.restartRun(7) && run.deck() == hero.startingDeck() && run.removedCards().empty() &&
                  run.addedCards().empty() && run.clearedNodes().empty(), "camp reset");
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
        auto run = start(hero.id);
        check(!run.previewCampUpgrade(9, 1) && !run.upgradeCardAtCamp(9, 1), "early upgrade");
        win(run, 0, 59);
        win(run, 6, 54);
        const auto original = run.deck();
        check(!run.upgradeCardAtCamp(9, original.size()) && !run.upgradeCardAtCamp(12, 1),
              "invalid index or unreachable camp");
        const auto* plus = run.previewCampUpgrade(9, 1);
        check(plus && plus->id == "strike+" && run.previewCampUpgrade(9, 1) == plus &&
                  run.deck() == original && run.upgradedCards().empty() && run.canEnterNode(9),
              "preview changed the run");
        auto cancelled = run;
        check(cancelled.restAtCamp(9) && !cancelled.upgradeCardAtCamp(9, 1), "rest after preview");
        check(run.upgradeCardAtCamp(9, 1), "first camp upgrade");
        auto expected = original;
        expected[1] = "strike+";
        check(run.deck() == expected && run.currentHp() == 54 && run.addedCards().empty() &&
                  run.removedCards().empty() && run.upgradedCards() == std::vector<std::string>{"strike+"},
              "upgrade changed other copies, HP, or reward history");
        check(!run.upgradeCardAtCamp(9, 0) && !run.restAtCamp(9) && !run.removeCardAtCamp(9, 0) &&
                  !run.upgradeCardAtCamp(11, 0), "repeated camp or upgrade at battle node");

        const auto config = run.buildBattleConfig(11);
        check(config && config->players.front().deck == expected, "lost upgrade after camp");
        ui::LocalBattleSession session(data, *config);
        check(session.startupStatus().succeeded(), "upgraded deck failed to load");
        const auto strike = drawUntilInHand(session, "strike+");
        const auto enemy = session.getState().enemies.front().unit;
        check(session.submitCommand({1, battle::PlayCard{strike, enemy.id}}).succeeded() &&
                  session.getState().enemies.front().unit.hp == enemy.hp - 9, "upgraded strike damage");

        win(run, 11, 40);
        check(!run.previewCampUpgrade(12, 1) && !run.upgradeCardAtCamp(12, 1) &&
                  run.canEnterNode(12) && run.deck() == expected, "upgraded the same copy twice");
        auto removal = run;
        check(removal.removeCardAtCamp(12, 1) && removal.removedCards().back() == "strike+" &&
                  !removal.upgradeCardAtCamp(12, 0), "remove upgraded copy");
        check(run.upgradeCardAtCamp(12, 0), "upgrade a different copy at second camp");
        expected[0] = "strike+";
        check(run.buildBattleConfig(4).value().players.front().deck == expected &&
                  run.upgradedCards().size() == 2, "boss deck missing upgrades");
        check(run.restartRun(7) && run.deck() == original && run.upgradedCards().empty(),
              "upgrade leaked into next run");
    }

    // Barricade's text stays the same. Its upgrade must actually reduce the cost.
    auto run = start("ironclad");
    win(run, 0, 63);
    check(run.claimRewardCard("barricade"), "reward setup");
    win(run, 6, 56);
    check(run.restAtCamp(9), "first camp rest");
    win(run, 11, 52);
    const auto index = run.deck().size() - 1;
    const auto* upgrade = run.previewCampUpgrade(12, index);
    check(upgrade && upgrade->cost == 2 && run.upgradeCardAtCamp(12, index) &&
              run.addedCards().back() == "barricade", "reward cost preview or history");
    ui::LocalBattleSession boss(data, run.buildBattleConfig(4).value());
    check(boss.startupStatus().succeeded(), "boss with upgraded reward");
    const auto card = drawUntilInHand(boss, "barricade+");
    check(boss.submitCommand({1, battle::PlayCard{card, std::nullopt}}).succeeded() &&
              boss.getState().players.front().energy == 1 &&
              boss.getState().players.front().unit.barricade, "upgraded reward cost or effect");
}

void events() {
    std::set<EventKind> first_events;
    for (unsigned seed = 1; seed <= 16; ++seed) {
        auto run = start("silent", seed);
        check(!run.eventOffer(7) && !run.resolveEvent(7, EventChoice::Pass), "early event");
        win(run, 1, 50);
        const auto first = run.eventOffer(7).value();
        first_events.insert(first.kind);
        for (int id : {7, 10}) {
            const auto offer = run.eventOffer(id).value();
            check((offer.kind == first.kind) == (id == 7), "repeated event");
            check(run.eventOffer(id).value().rewardId == offer.rewardId, "rerolled preview");
            const auto hp = run.currentHp();
            auto pass = run;
            check(pass.resolveEvent(id, EventChoice::Pass) &&
                      pass.currentHp() == hp + (offer.kind == EventKind::Archive ? 10 : 0) &&
                      pass.deck() == run.deck() && pass.relics() == run.relics(), "pass");
            check(run.resolveEvent(id, EventChoice::TakeReward) && !run.eventOffer(id) &&
                      !run.resolveEvent(id, EventChoice::Pass), "repeat claim");
            if (offer.kind == EventKind::Altar) {
                check(run.currentHp() == hp - 8 && run.relics().back() == offer.rewardId,
                      "altar payment");
            } else {
                check(run.currentHp() == hp && run.deck().back() == offer.rewardId &&
                          data->findCard(offer.rewardId)->rarity == content::CardRarity::Rare,
                      "archive reward");
            }
            if (id == 7) win(run, 3, 30);
        }
        check(run.restartRun(seed) && run.relics().size() == 1 && run.currentHp() == 70, "reset");
        win(run, 1, 8);
        if (first.kind == EventKind::Altar) {
            check(!run.resolveEvent(7, EventChoice::TakeReward) && run.currentHp() == 8 &&
                      run.relics().size() == 1 && run.resolveEvent(7, EventChoice::Pass),
                  "lethal sacrifice");
            run.restartRun(seed);
            win(run, 1, 9);
            auto last_hp = run;
            check(last_hp.resolveEvent(7, EventChoice::TakeReward) && last_hp.currentHp() == 1 &&
                      last_hp.buildBattleConfig(3).value().players.front().initialHp == 1,
                  "minimum surviving HP");
            for (const auto& id : data->availableRelics(run.relics())) {
                check(run.claimRewardRelic(id), "fill relic slots");
            }
            check(run.eventOffer(7).value().rewardId.empty() &&
                      !run.resolveEvent(7, EventChoice::TakeReward) && run.currentHp() == 9 &&
                      run.resolveEvent(7, EventChoice::Pass), "empty relic pool");
        } else {
            run.restartRun(seed);
            win(run, 1, 69);
            check(run.eventOffer(7).value().recoveryOnPass == 1 &&
                      run.resolveEvent(7, EventChoice::Pass) && run.currentHp() == 70,
                  "archive overheal");
        }
    }
    check(first_events.size() == 2, "fixed event order");
}

void interruptedRun() {
    auto run = start();
    win(run, 0, 47);
    auto state = victory(5);
    check(run.completeBattle(4, state) == PostBattleRoute::Invalid, "unauthorized lift");
    state.outcome = battle::BattleOutcome::Undecided;
    check(run.completeBattle(5, state) == PostBattleRoute::Invalid && run.currentHp() == 47 &&
              run.currentNodeId() == 0, "unfinished battle advanced the route");
    state.outcome = battle::BattleOutcome::Defeat;
    state.players.front().unit.hp = 0;
    check(run.completeBattle(5, state) == PostBattleRoute::DefeatResult && run.isFinished() &&
              !run.isVictory() && !run.canEnterNode(6) && !run.restAtCamp(9), "play after defeat");
    check(run.restartRun(1) && !run.isFinished() && run.currentHp() == run.maxHp() &&
              run.currentNodeId() == -1 && run.canEnterNode(1), "defeat restart");
}

}  // namespace

int main() {
    try {
        allRoutes();
        camps();
        campUpgrades();
        events();
        interruptedRun();
        std::cout << "Camp, upgrade, event, defeat and restart checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
