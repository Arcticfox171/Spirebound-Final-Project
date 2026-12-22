#include "ui/RaceView.h"

#include "ui/MainMenuScene.h"
#include "ui/ResultScene.h"
#include "ui/UiTheme.h"

namespace ui {
namespace {
using namespace theme;
using std::to_string;

std::string status(const race::Progress& p) {
    if (p.victory) return "已通关";
    return "第 " + to_string(p.floor) + " 层" + (p.done ? " · 阵亡" : "");
}

std::string details(const race::Progress& p) {
    return status(p) + "     生命 " + to_string(p.hp) + " / " + to_string(p.maxHp) +
           "\n普通 " + to_string(p.normal) + "    精英 " + to_string(p.elite) +
           "    营地与事件 " + to_string(p.stops) +
           "\n路线" + (p.shortcut ? "（含捷径）" : "  ") + "  +" + to_string(p.routePoints()) +
           "\n无伤 " + to_string(p.flawless) + "    速胜 " + to_string(p.quick) +
           "    +" + to_string(p.skillPoints()) +
           "\n首领  +" + (p.victory ? "500" : "0") + "    余血  +" + to_string(p.healthPoints());
}

void setText(cocos2d::Label* label, const std::string& text) {
    if (label->getString() != text) label->setString(text);
}
}  // namespace

void attachRaceHud(cocos2d::Scene* scene, const std::shared_ptr<race::Room>& room,
                   const cocos2d::Vec2& position, std::shared_ptr<IBattleSession> battle) {
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    auto* panel = createBoxNode({284, 50}, kPanelFill, kPanelBorder);
    panel->setPosition(origin + position);
    scene->addChild(panel, 10);
    auto* scores = createStyledLabel("", 16, kTextGold);
    scores->setPositionY(11);
    panel->addChild(scores);
    auto* info = createStyledLabel("", 14, kTextBlue);
    info->setPositionY(-11);
    panel->addChild(info);
    // Poll across maps, overlays, combat and rewards, even if nobody clicks.
    auto tick = [room, battle, scores, info](float) {
        room->poll();
        if (room->solo()) {
            setText(scores, "连接已结束 · 已转单人冒险");
            setText(info, "保留当前进度，按单人模式结算");
            return;
        }
        if (battle && !battle->getState().players.empty()) {
            if (battle->isFinished()) room->finishFight(battle->getState(), battle->getLog());
            else room->updateHp(battle->getState().players.front().unit.hp);
        }
        const auto& other = room->peer();
        setText(scores, "竞逐   我方 " + to_string(room->me().total()) + "   /   对手 " +
                        to_string(other.total()) + " 分");
        setText(info, status(other) + " · " + to_string(other.hp) + " HP   #" +
                      to_string(room->board().seed));
    };
    tick(0);
    panel->schedule(tick, 0.05f, "seed-race");
}

cocos2d::Scene* createRaceResult(std::shared_ptr<adventure::AdventureRun> run,
                                 std::shared_ptr<race::Room> room) {
    auto* scene = cocos2d::Scene::create();
    auto* director = cocos2d::Director::getInstance();
    const auto origin = director->getVisibleOrigin();
    if (auto* bg = createFullScreenBg("art/bg_main_menu.png", director->getVisibleSize(), origin))
        scene->addChild(bg, -2);
    scene->addChild(cocos2d::LayerColor::create(cocos2d::Color4B(8, 12, 20, 190)), -1);
    auto place = [scene, origin](cocos2d::Node* n, float x, float y) {
        n->setPosition(origin + cocos2d::Vec2(x, y));
        scene->addChild(n);
    };
    auto* title = createStyledLabel("等待对手完成冒险", 40, kTextGold);
    place(title, 640, 642);
    const auto* hero = run->data()->findCharacter(run->characterId());
    place(createStyledLabel("同种竞逐    /    " + hero->name + "    /    种子 " +
                            to_string(room->board().seed), 20, kTextSecondary), 640, 584);
    std::array<cocos2d::Label*, 2> totals{}, lines{};
    for (int i = 0; i < 2; ++i) {
        const float x = i ? 890 : 390;
        const auto color = i ? kTextBlue : kTextGold;
        place(createBoxNode({460, 360}, kPanelFill, i ? kPanelBorder : kGoldBorder), x, 362);
        place(createStyledLabel(i ? "对手" : "你的成绩", 22, color), x, 502);
        totals[i] = createStyledLabel("", 46, color);
        place(totals[i], x, 441);
        lines[i] = createStyledLabel("", 21, kTextPrimary);
        lines[i]->setLineSpacing(10);
        lines[i]->setAlignment(cocos2d::TextHAlignment::CENTER);
        place(lines[i], x, 303);
    }
    auto* leave = createActionButton("离开房间 · 单人结算", {260, 54}, kPanelFillSoft,
        kPanelBorder, kTextPrimary, 20, [room, run] {
            room->leave();
            cocos2d::Director::getInstance()->replaceScene(ResultScene::createScene(run));
        });
    place(leave, 640, 94);
    auto* menu = createActionButton("返回主菜单", {240, 54}, kBronzeFill, kGoldBorder,
        kTextGold, 21, [room] {
            room->leave();
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    place(menu, 640, 94);
    menu->setVisible(false);
    auto update = [room, run, title, totals, lines, leave, menu](float) {
        room->poll();
        if (room->solo()) {
            cocos2d::Director::getInstance()->replaceScene(ResultScene::createScene(run));
            return;
        }
        const auto& me = room->me();
        const auto& peer = room->peer();
        for (int i = 0; i < 2; ++i) {
            const auto& p = i ? peer : me;
            setText(totals[i], to_string(p.total()) + " 分");
            setText(lines[i], details(p));
        }
        if (room->board().finished()) {
            const auto diff = me.total() - peer.total();
            setText(title, diff == 0 ? "同分 · 平局" :
                    (diff > 0 ? "竞逐胜利  ·  领先 " : "竞逐落败  ·  落后 ") +
                    to_string(std::abs(diff)) + " 分");
            leave->setVisible(false);
            menu->setVisible(true);
        } else if (!me.done) {
            setText(title, "正在确认成绩");
        } else {
            setText(title, "等待对手完成冒险");
        }
    };
    scene->schedule(update, 0.05f, "race-result");
    return scene;
}

}  // namespace ui
