#include "race/SeedRace.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace race;
using adventure::AdventureRun;
using lan::Phase;
using namespace std::chrono_literals;

void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

template<class Step, class Ready>
void waitFor(Step step, Ready ready) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!ready()) {
        check(std::chrono::steady_clock::now() < deadline, "LAN timeout");
        step();
        std::this_thread::sleep_for(1ms);
    }
}

struct Pair {
    Room a, b;
    std::shared_ptr<AdventureRun> left, right;
    Pair() {
        check(a.host(0) && b.network.join("127.0.0.1", a.network.port()), "connect");
        auto sync = [&] { a.network.poll(); b.network.poll(); };
        waitFor(sync, [&] { return b.network.state().phase == Phase::Lobby; });
        check(a.network.selectCharacter("ironclad") && b.network.selectCharacter("silent") &&
              a.network.setReady(true) && b.network.setReady(true), "choose");
        waitFor(sync, [&] { return a.network.state().players[1].ready; });
        check(!a.network.startBattle() && a.network.takeNotice() == "same_hero_required",
              "must enforce same hero on host");
        check(b.network.selectCharacter("ironclad") && b.network.setReady(true), "reselect");
        waitFor(sync, [&] { return a.network.state().players[1].character == "ironclad" &&
                                   a.network.state().players[1].ready; });
        check(a.network.startBattle(), "race start");
        waitFor(sync, [&] { return b.network.state().phase == Phase::Playing; });
        left = a.begin();
        right = b.begin();
        check(left && right && a.board().seed == b.board().seed && a.board().seed,
              "seed mismatch");
        check(left->deck() == right->deck() && left->relics() == right->relics(), "loadout");
    }

    template<class Ready>
    void until(Ready ready) {
        waitFor([&] { a.poll(); b.poll(); check(!a.solo() && !b.solo(), "unexpected fallback"); },
                ready);
    }
};

battle::BattleState result(int hp, int rounds = 3) {
    battle::BattleState s;
    s.players.emplace_back();
    s.players[0].unit.id = 1;
    s.players[0].unit.hp = hp;
    s.round = rounds;
    s.outcome = hp ? battle::BattleOutcome::Victory : battle::BattleOutcome::Defeat;
    return s;
}

void testIndependentProgress() {
    Pair pair;
    auto& a = pair.a;
    auto& b = pair.b;
    a.enterFight(1, 80);
    b.enterFight(0, 80);
    a.updateHp(70);
    b.updateHp(42);
    pair.until([&] { return b.peer().hp == 70 && a.peer().hp == 42; });
    a.finishFight(result(76), {});
    b.finishFight(result(0), {});
    pair.until([&] { return a.peer().done && b.peer().total() == 60; });
    check(!a.board().finished() && b.me().total() == 0, "first death must wait");
    a.enterFight(4, 76);
    pair.until([&] { return b.peer().floor == 6; });
    check(a.me().total() == 60, "lift cannot earn points before victory");
    a.finishFight(result(40, 8), {});
    pair.until([&] { return b.board().finished() && a.board().finished(); });
    check(a.me().total() == 810 && a.me().shortcut && b.peer().total() == a.me().total(),
          "shortcut or final HP bonus");
    b.leave();
    for (int i = 0; i < 10; ++i) a.poll();
    check(!a.solo() && a.board().finished(), "settlement must stay locked");
}

void testRealBattleAndTie() {
    Pair pair;
    auto play = [](Room& room, AdventureRun& run) {
        room.enterFight(0, run.currentHp());
        ui::LocalBattleSession fight(run.data(), *run.buildBattleConfig(0));
        check(fight.startupStatus().succeeded(), "battle init");
        for (int i = 0; !fight.isFinished() && i < 50; ++i) {
            check(fight.submitCommand({1, battle::EndTurn{}}).succeeded(), "end turn");
            room.updateHp(fight.getState().players.front().unit.hp);
        }
        check(run.completeBattle(0, fight.getState()) == adventure::PostBattleRoute::DefeatResult,
              "real defeat");
        room.finishFight(fight.getState(), fight.getLog());
        return fight.getState().round;
    };
    const auto rounds = play(pair.a, *pair.left);
    check(rounds == play(pair.b, *pair.right), "same decisions should be reproducible");
    pair.until([&] { return pair.a.board().finished() && pair.b.board().finished(); });
    check(pair.a.me().total() == pair.a.peer().total() && !pair.b.me().victory, "draw");
}

void testDisconnect() {
    for (bool hostLeaves : {false, true}) {
        for (bool waiting : {false, true}) {
            Pair pair;
            auto& survivor = hostLeaves ? pair.b : pair.a;
            auto& run = hostLeaves ? *pair.right : *pair.left;
            survivor.enterFight(1, 80);
            const auto s = result(waiting ? 0 : 61);
            run.completeBattle(1, s);
            survivor.finishFight(s, {});
            pair.until([&] { return survivor.me().hp == (waiting ? 0 : 61); });
            (hostLeaves ? pair.a : pair.b).leave();
            waitFor([&] { survivor.poll(); }, [&] { return survivor.solo(); });
            check(survivor.network.state().phase == Phase::Offline, "room not released");
            check(waiting ? run.isFinished() && !run.isVictory() :
                            run.currentHp() == 61 && run.canEnterNode(4), "lost solo progress");
            if (!waiting) {
                check(run.completeBattle(4, result(12)) == adventure::PostBattleRoute::VictoryResult,
                      "solo completion");
                check(run.isVictory() && !survivor.board().finished(), "false race result");
            }
        }
    }
}

void testRules() {
    auto data = std::make_shared<content::GameplayData>();
    Referee ref(data);
    check(ref.start({{{"ironclad", true}, {"ironclad", true}}}).empty(), "ref start");
    auto act = [&](const std::string& command) { return ref.act(lan::Seat::Host, command).empty(); };
    check(!act("enter 4 80") && !act("visit 1 80") && !act("end 4 80 1 0") &&
          !act("hp 0 40") && !act("enter 0 99") && !act("enter 0 80 trailing"), "invalid input");
    check(act("enter 1 80") && !act("enter 0 80") && !act("hp 0 80") &&
          !act("end 1 90 1 0") && !act("end 1 30 0 0") && act("end 1 70 4 1"), "fight validation");
    check(!act("end 1 70 4 1") && act("visit 7 70") && !act("visit 7 70") &&
          !act("enter 4 70"), "duplicate or illegal route");
    battle::BattleEvent e;
    e.data = battle::DamageDealt{1, 10, 10, 0};
    check(!tookDamage({e}, 1), "blocked damage");
    e.data = battle::DamageDealt{1, 10, 6, 4};
    battle::BattleEvent heal;
    heal.data = battle::HpHealed{1, 6};
    check(tookDamage({e, heal}, 1) && !tookDamage({e}, 2), "healing masked damage");
    e.data = battle::HpLost{1, 2, battle::HpLossCause::Poison};
    check(tookDamage({e}, 1), "poison");
    Progress hp;
    hp.hp = 35; hp.maxHp = 70; hp.victory = true;
    check(hp.healthPoints() == 40, "normalize HP");
}

void testScoring() {
    Pair pair;
    battle::BattleEvent hit;
    hit.data = battle::DamageDealt{1, 8, 2, 6};
    for (auto* room : {&pair.a, &pair.b}) {
        const bool fast = room == &pair.a;
        room->enterFight(0, 80);
        room->finishFight(result(80, fast ? 3 : 4), {hit});
        room->enterFight(5, 80);
        room->finishFight(result(80, 4), {});
        room->visit(9, 80);
        room->enterFight(2, 80);
        room->finishFight(result(70, fast ? 5 : 6), {hit});
        room->visit(12, 80);
        room->enterFight(4, 80);
        room->finishFight(result(60, fast ? 8 : 9), {hit});
    }
    pair.until([&] { return pair.a.board().finished() && pair.b.board().finished(); });
    const auto& a = pair.a.me();
    check(a.routePoints() == 200 && a.flawless == 1 && a.quick == 3 &&
          a.healthPoints() == 60 && a.total() == 796, "full-route points");
    check(pair.b.me().quick == 0 && pair.b.me().total() == 772, "speed cutoffs");
}

void testRoutes() {
    auto data = std::make_shared<content::GameplayData>();
    AdventureRun map(data);
    int routes = 0, low = 1000, high = 0;
    auto walk = [&](auto&& self, int id, std::vector<int> path) -> void {
        path.push_back(id);
        const auto* node = map.findNode(id);
        if (!node->nextNodeIds.empty()) {
            for (int next : node->nextNodeIds) self(self, next, path);
            return;
        }
        Pair pair;
        for (auto* room : {&pair.a, &pair.b}) {
            for (int step : path) {
                if (map.findNode(step)->isBattle()) {
                    room->enterFight(step, 80);
                    room->finishFight(result(80), {});
                } else room->visit(step, 80);
            }
        }
        pair.until([&] { return pair.a.board().finished() && pair.b.board().finished(); });
        const int score = pair.a.me().total();
        check(score == pair.b.me().total() && score == pair.b.peer().total(), "race divergence");
        check(pair.a.me().victory && score >= 800 && score <= 900, "perfect route balance");
        low = std::min(low, score);
        high = std::max(high, score);
        ++routes;
    };
    for (const auto& n : map.mapNodes()) if (n.layer == 0) walk(walk, n.id, {});
    check(routes > 1 && high - low <= 60, "excessive route bias");
    std::cout << "Perfect routes: " << routes << ", range " << low << " - " << high << '\n';
}

void testRolls() {
    auto data = std::make_shared<content::GameplayData>();
    for (const auto& hero : data->characters()) {
        for (unsigned seed = 1; seed <= 64; ++seed) {
            AdventureRun a(data), b(data);
            check(a.startNewRun(hero.id, seed, true) && b.startNewRun(hero.id, seed, true), "start");
            (void)a.generateRewardOffer(0);
            for (int node : {1, 2, 11}) {
                const auto l = a.generateRewardOffer(node), r = b.generateRewardOffer(node);
                check(l.cardChoices == r.cardChoices && l.relicReward == r.relicReward,
                      "reward mismatch");
                if (seed == 1 && node == 2) {
                    const bool iron = hero.id == "ironclad";
                    check(l.cardChoices.at(0) == (iron ? "insight" : "backflip") &&
                          l.relicReward == (iron ? "anchor" : "vajra"), "portable loot regression");
                }
            }
            const auto lc = a.buildBattleConfig(1), rc = b.buildBattleConfig(1);
            ui::LocalBattleSession l(data, *lc), r(data, *rc);
            const auto& lh = l.getState().players.at(0).hand;
            const auto& rh = r.getState().players.at(0).hand;
            check(lh.size() == rh.size(), "opening hand size");
            for (size_t i = 0; i < lh.size(); ++i)
                check(lh[i].definitionId == rh[i].definitionId, "opening draw");
            a.completeBattle(1, result(60));
            b.completeBattle(1, result(60));
            const auto x = a.eventOffer(7), y = b.eventOffer(7);
            check(x && y && x->kind == y->kind && x->rewardId == y->rewardId, "event mismatch");
        }
    }
}
}  // namespace

int main() {
    try {
        testRules();
        testRolls();
        testIndependentProgress();
        testScoring();
        testRealBattleAndTie();
        testDisconnect();
        testRoutes();
        std::cout << "Seed race passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
