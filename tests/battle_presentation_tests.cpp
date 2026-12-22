// Standalone C++17 tests, no Cocos window required. See README for build commands.
#include "ui/battle/BattlePresentation.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {

using namespace battle;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

BattleConfig encounter(int hp, std::vector<CardId> deck) {
    BattleConfig config;
    PlayerSetup player;
    player.characterId = "silent";
    player.maxHp = 70;
    player.deck = std::move(deck);
    config.players.push_back(player);
    config.enemies.push_back({"guardian", hp});
    return config;
}

void play(ui::LocalBattleSession& session, const CardId& card) {
    const auto& hand = session.getState().players.front().hand;
    const auto found = std::find_if(hand.begin(), hand.end(), [&](const CardInstance& instance) {
        return instance.definitionId == card;
    });
    check(found != hand.end(), "missing card " + card);
    const auto info = session.findCardInfo(card).value();
    const auto target = info.targetType == TargetType::SingleEnemy
                            ? std::optional<EntityId>{session.getState().enemies.front().unit.id}
                            : std::nullopt;
    check(session.submitCommand({1, PlayCard{found->id, target}}).succeeded(), "play " + card);
}

std::deque<ui::BattleStep> endTurn(ui::LocalBattleSession& session, EntityId player = 1) {
    std::deque<ui::BattleStep> steps;
    session.setUpdateListener([&](const BattleState&, const std::vector<BattleEvent>& events) {
        ui::enqueueBattleEvents(steps, events);
    });
    const auto status = session.submitCommand({player, EndTurn{}});
    session.setUpdateListener(nullptr);
    check(status.succeeded(), "end turn");
    return steps;
}

void poisonTransition() {
    // The same values as the seed 91 adventure, without depending on the reward RNG.
    ui::LocalBattleSession session(nullptr, encounter(66, {"deadly_poison+", "defend"}));
    check(session.startupStatus().succeeded(), "start");
    check(session.getState().enemies.front().intent->amount == 6, "initial slash");
    play(session, "deadly_poison+");
    play(session, "defend");
    auto display = session.getState();
    const auto& boss = display.enemies.front();
    check(boss.unit.hp == 66 && boss.unit.poison == 7 && boss.unit.block == 0 &&
              boss.phaseIndex == 0 && boss.actionHistory.empty(), "preview mutated the boss");
    check(boss.intent->actionId == "enraged" && boss.intent->estimatedDamageByTarget.at(0) == 12,
          "preview before EndTurn");
    const auto steps = endTurn(session);
    check(steps.size() == 3 && steps[0].preview && !steps[1].preview, "preview, action, tail");
    check(session.getState().enemies.front().intent->amount == 8, "next round");
    ui::applyCombatDisplay(display, steps[0]);
    check(display.phase == BattlePhase::EnemyTurn && display.round == 1 &&
              boss.phaseIndex == 1 && boss.unit.hp == 59 && boss.unit.poison == 6 &&
              boss.unit.block == 6 && boss.intent->amount == 12, "phase before the hit");
    check(display.players.front().unit.hp == 70 && display.players.front().unit.block == 5,
          "premature hit");
    check(std::holds_alternative<EnemyAction>(steps[1].events.front().data), "action order");
    ui::applyCombatDisplay(display, steps[1]);
    check(!boss.intent && display.players.front().unit.hp == 63 &&
              display.players.front().unit.block == 0, "blocked hit");
    check(ui::phaseName(0) == "第1阶段" && ui::phaseName(1) == "第2阶段", "phase labels");
}

void poisonBoundaries() {
    ui::LocalBattleSession weak(nullptr, encounter(68, {"neutralize", "deadly_poison"}));
    play(weak, "neutralize");
    play(weak, "deadly_poison");
    const auto& intent = *weak.getState().enemies.front().intent;
    check(ui::describeIntent(intent, 1, false).value == "9", "weak + exactly half HP");
    check(endTurn(weak).front().preview->intent.estimatedDamageByTarget.at(0) == 9,
          "weakened attack");

    ui::LocalBattleSession above(nullptr, encounter(66, {"deadly_poison"}));
    play(above, "deadly_poison");
    check(endTurn(above).front().preview->intent.amount == 6, "poison counted twice");

    ui::LocalBattleSession lethal(nullptr, encounter(5, {"deadly_poison"}));
    play(lethal, "deadly_poison");
    check(lethal.getState().enemies.front().intent->actionId == "poison_lethal",
          "lethal poison advertised an attack");
    check(endTurn(lethal).size() == 1 && lethal.isFinished(), "phantom action after death");
}

void cooperativeTargets() {
    EnemyIntent both{"bite", EnemyIntentType::Attack, {2, 1}, 7, {7, 7}};
    check(ui::describeIntent(both, 1, true).value == "队友 7 / 你 7", "equal damage targets");
    both.estimatedDamageByTarget = {0, 5};
    check(ui::describeIntent(both, 2, true).value == "你 0 / 队友 5", "target order or zero damage");
    both.estimatedDamageByTarget.clear();
    check(ui::describeIntent(both, 2, true).value == "你 7 / 队友 7", "base fallback");

    auto config = encounter(120, {"defend"});
    config.players.front().initialHp = 5;
    config.players.push_back(config.players.front());
    config.players.back().initialHp = 70;
    config.enemies = {{"fungi_beast"}, {"red_louse"}};
    ui::LocalBattleSession session(nullptr, config, 2, true);
    check(endTurn(session, 1).size() == 1, "wait for other player");
    auto display = session.getState();
    auto steps = endTurn(session, 2);
    check(steps.size() == 5, "two sequential enemy attacks");
    check(ui::describeIntent(steps[0].preview->intent, 2, true).value == "队友 5", "first target");
    for (int i = 0; i < 3; ++i) ui::applyCombatDisplay(display, steps[i]);
    check(display.players[0].unit.hp == 0 && display.players[1].unit.hp == 70, "retarget timing");
    check(ui::describeIntent(*display.enemies[1].intent, 2, true).value == "你 4", "retarget");
    check(session.getState().players[1].unit.hp == 66, "retarget damage");
}

void effectHelp() {
    ui::LocalBattleSession session(nullptr, encounter(120, {"strike"}));
    const auto help = [&](const CardId& id) {
        return ui::explainCardEffects(session.findCardInfo(id).value().description);
    };
    const auto wish = help("wish");
    const auto upgraded = help("wish+");
    check(wish.find("2层金属化") != std::string::npos &&
              upgraded.find("3层金属化") != std::string::npos &&
              upgraded.find("自身回合结束时") != std::string::npos &&
              upgraded.find("每点力量") != std::string::npos, "wish and its two effects");
    const auto bash = help("bash");
    check(bash.find("25%") != std::string::npos && bash.find("剩余回合") != std::string::npos,
          "vulnerable magnitude and duration");
    const auto cloud = help("crippling_cloud");
    check(cloud.find("无视格挡") != std::string::npos &&
              cloud.find("降低 25%") != std::string::npos &&
              cloud.find("消耗堆") != std::string::npos, "poison, weak and exhaust");
    check(help("strike") == session.findCardInfo("strike")->description, "unrelated keywords");
}

void rejectedStart() {
    auto config = encounter(120, {"defend"});
    config.enemies.front().enemyId = "missing_enemy";
    ui::LocalBattleSession session(nullptr, config);
    check(session.startupStatus().error == BattleError::InvalidContent &&
              session.startupStatus().message.find("missing_enemy") != std::string::npos &&
              session.getState().phase == BattlePhase::NotStarted, "missing startup error");
}

}  // namespace

int main() {
    try {
        poisonTransition();
        poisonBoundaries();
        cooperativeTargets();
        rejectedStart();
        effectHelp();
        std::cout << "5/5 battle presentation test groups passed\n";
    } catch (const std::exception& error) {
        std::cerr << "Battle presentation failure: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
