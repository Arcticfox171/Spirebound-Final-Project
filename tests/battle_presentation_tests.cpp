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

void liveCardPreviews() {
    // 1. Strength + Vulnerable vs actual BattleEngine damage (Ironclad)
    {
        BattleConfig config;
        config.rules.energyPerTurn = 10;
        config.rules.cardsPerTurn = 6;
        PlayerSetup player;
        player.characterId = "ironclad";
        player.maxHp = 80;
        player.deck = {"inflame", "bash", "strike", "twin_strike", "body_slam", "defend"};
        config.players.push_back(player);
        config.enemies.push_back({"guardian", 120});

        ui::LocalBattleSession session(nullptr, config);
        check(session.startupStatus().succeeded(), "preview ironclad start");
        const auto boss_id = session.getState().enemies.front().unit.id;

        // Baseline: unmodified strike & body_slam at 0 block
        const auto base_strike = session.previewCard("strike", session.getState(), boss_id).value();
        check(base_strike.description == "造成6点伤害。" &&
                  base_strike.trend == ui::CardValueTrend::Normal,
              "baseline strike");
        const auto zero_slam = session.previewCard("body_slam", session.getState(), boss_id).value();
        check(zero_slam.description == "造成等于自身格挡的伤害（当前0点）。", "zero body slam");

        // Play Inflame (+2 Strength) + Bash (+2 Vulnerable)
        play(session, "inflame");
        play(session, "bash");
        const auto after_str_vuln = session.getState();

        // Body slam at 0 block stays 0 even with Strength +2 and Vulnerable
        const auto zero_slam_buffed = session.previewCard("body_slam", after_str_vuln, boss_id).value();
        check(zero_slam_buffed.description == "造成等于自身格挡的伤害（当前0点）。",
              "zero body slam ignores strength");

        // Strike: (6 + 2) * 125 / 100 = 10
        const auto strike_preview = session.previewCard("strike", after_str_vuln, boss_id).value();
        check(strike_preview.description == "造成10点伤害。" &&
                  strike_preview.trend == ui::CardValueTrend::Buffed &&
                  strike_preview.tooltip.find("力量 2") != std::string::npos &&
                  strike_preview.tooltip.find("目标易伤 +25%") != std::string::npos,
              "strength + vulnerable strike preview");
        const int hp_before_strike = session.getState().enemies.front().unit.hp;
        play(session, "strike");
        check(hp_before_strike - session.getState().enemies.front().unit.hp == 10,
              "strike actual damage matches preview");

        // Twin Strike: (5 + 2) * 125 / 100 = 8 per hit (16 total)
        const auto twin_preview = session.previewCard("twin_strike", session.getState(), boss_id).value();
        check(twin_preview.description == "造成两次8点伤害。" &&
                  twin_preview.targetSummary.find("16") != std::string::npos,
              "twin strike preview");

        // Defend (+5 block) -> Body Slam: (5 + 2) * 125 / 100 = 8
        play(session, "defend");
        const auto slam_preview = session.previewCard("body_slam", session.getState(), boss_id).value();
        check(slam_preview.description == "造成等于自身格挡的伤害（当前8点）。" &&
                  slam_preview.trend == ui::CardValueTrend::Buffed,
              "body slam preview");
        const int hp_before_slam = session.getState().enemies.front().unit.hp;
        play(session, "body_slam");
        check(hp_before_slam - session.getState().enemies.front().unit.hp == 8,
              "body slam actual damage matches preview");
    }

    // 2. Dexterity on Defend/Iron Wave vs Entrench (no Dexterity)
    {
        BattleConfig config;
        config.rules.energyPerTurn = 10;
        config.rules.cardsPerTurn = 5;
        PlayerSetup player;
        player.characterId = "silent";
        player.maxHp = 70;
        player.deck = {"footwork", "defend", "entrench", "deadly_poison", "bane"};
        config.players.push_back(player);
        config.enemies.push_back({"guardian", 120});

        ui::LocalBattleSession session(nullptr, config);
        check(session.startupStatus().succeeded(), "preview silent start");
        const auto boss_id = session.getState().enemies.front().unit.id;

        play(session, "footwork");  // +2 Dexterity
        const auto defend_preview = session.previewCard("defend", session.getState(), boss_id).value();
        check(defend_preview.description == "获得7点格挡。" &&
                  defend_preview.trend == ui::CardValueTrend::Buffed &&
                  defend_preview.tooltip.find("敏捷 2") != std::string::npos,
              "dexterity defend preview");
        play(session, "defend");
        check(session.getState().players.front().unit.block == 7,
              "defend actual block matches preview");

        const auto entrench_preview =
            session.previewCard("entrench", session.getState(), boss_id).value();
        check(entrench_preview.description == "使当前格挡翻倍（当前+7点）。",
              "entrench ignores dexterity");
        play(session, "entrench");
        check(session.getState().players.front().unit.block == 14,
              "entrench actual block matches preview");

        // Bane & Catalyst before and after poison
        const auto bane_unpoisoned = session.previewCard("bane", session.getState(), boss_id).value();
        check(bane_unpoisoned.description == "造成7点伤害，目标中毒时追加7点。" &&
                  bane_unpoisoned.trend == ui::CardValueTrend::Normal,
              "bane unpoisoned");
        play(session, "deadly_poison");
        const auto bane_poisoned = session.previewCard("bane", session.getState(), boss_id).value();
        check(bane_poisoned.description == "目标已中毒：造成两次7点伤害。" &&
                  bane_poisoned.trend == ui::CardValueTrend::Buffed,
              "bane poisoned");
        const auto cat_preview = session.previewCard("catalyst", session.getState(), boss_id).value();
        check(cat_preview.description == "使中毒层数翻倍（+5→10层）。消耗。" &&
                  cat_preview.trend == ui::CardValueTrend::Buffed,
              "catalyst preview");
        const auto cat_plus_preview =
            session.previewCard("catalyst+", session.getState(), boss_id).value();
        check(cat_plus_preview.description == "使中毒层数变为3倍（+10→15层）。消耗。",
              "catalyst+ preview");
    }

    // 3. Weak, Weak+Vulnerable cancellation, and mixed-status AoE across two enemies
    {
        BattleConfig config;
        PlayerSetup player;
        player.characterId = "silent";
        player.maxHp = 70;
        player.deck = {"strike", "dagger_spray"};
        config.players.push_back(player);
        config.enemies = {{"red_louse"}, {"green_louse"}};

        ui::LocalBattleSession session(nullptr, config);
        auto state = session.getState();
        const auto e1 = state.enemies[0].unit.id;
        const auto e2 = state.enemies[1].unit.id;

        state.enemies[0].unit.vulnerable = 2;
        const auto strike_e1 = session.previewCard("strike", state, e1).value();
        const auto strike_e2 = session.previewCard("strike", state, e2).value();
        check(strike_e1.description == "造成7点伤害。" &&
                  strike_e1.trend == ui::CardValueTrend::Buffed,
              "target 1 vulnerable");
        check(strike_e2.description == "造成6点伤害。" &&
                  strike_e2.trend == ui::CardValueTrend::Normal,
              "target 2 normal");

        const auto aoe_mixed = session.previewCard("dagger_spray", state, e1).value();
        check(aoe_mixed.description == "对所有敌人造成两次5/4点伤害。" &&
                  aoe_mixed.trend == ui::CardValueTrend::Buffed,
              "aoe per-enemy preview");

        state.players[0].unit.weak = 1;
        const auto weak_vs_vuln = session.previewCard("strike", state, e1).value();
        const auto weak_vs_normal = session.previewCard("strike", state, e2).value();
        check(weak_vs_vuln.description == "造成6点伤害。" &&
                  weak_vs_vuln.trend == ui::CardValueTrend::Normal,
              "weak + vulnerable cancels to 100%");
        check(weak_vs_normal.description == "造成4点伤害。" &&
                  weak_vs_normal.trend == ui::CardValueTrend::Debuffed,
              "weak reduces damage by 25%");
    }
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
        liveCardPreviews();
        std::cout << "6/6 battle presentation test groups passed\n";
    } catch (const std::exception& error) {
        std::cerr << "Battle presentation failure: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
