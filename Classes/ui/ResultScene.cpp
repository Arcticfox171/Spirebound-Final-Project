#include "ui/ResultScene.h"

#include "ui/MainMenuScene.h"
#include "ui/MapScene.h"
#include "ui/UiTheme.h"

#include <string>
#include <utility>

namespace ui {

cocos2d::Scene* ResultScene::createScene(std::shared_ptr<adventure::AdventureRun> run) {
    auto* scene = new (std::nothrow) ResultScene();
    if (scene != nullptr && scene->initWithRun(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool ResultScene::initWithRun(std::shared_ptr<adventure::AdventureRun> run) {
    if (!cocos2d::Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -3);
    if (auto* bg = theme::createFullScreenBg("art/bg_main_menu.png", visible_size, origin)) {
        bg->setColor(cocos2d::Color3B(110, 115, 130));
        addChild(bg, -2);
    }
    addChild(cocos2d::LayerColor::create(cocos2d::Color4B(8, 10, 16, 155)), -1);

    const bool victory = run_->isVictory();
    auto* banner = theme::createStyledLabel(
        victory ? "胜 利 ！ 征 服 灰 烬 尖 塔" : "败 北 · 止 步 尖 塔",
        46.0f, victory ? theme::kTextGold : theme::kTextRed, true);
    banner->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 86.0f));
    addChild(banner, 2);

    // Left hero showcase
    if (auto* hero_sprite = theme::createFittedSprite(
            theme::heroSpritePath(run_->characterId()), cocos2d::Size(320.0f, 320.0f))) {
        hero_sprite->setPosition(cocos2d::Vec2(origin.x + 250.0f, cy + 12.0f));
        if (!victory) {
            hero_sprite->setColor(cocos2d::Color3B(130, 120, 125));
        }
        addChild(hero_sprite, 2);
    }

    // Right summary scroll
    const cocos2d::Size summary_size(680.0f, 330.0f);
    auto* summary = cocos2d::Node::create();
    summary->setPosition(cocos2d::Vec2(origin.x + 780.0f, cy + 12.0f));
    summary->addChild(theme::createBoxNode(
        summary_size, theme::kPanelFill, victory ? theme::kGoldBorder : theme::kPanelBorder));
    addChild(summary, 2);

    std::string hero_name = run_->characterId();
    if (const auto* hero = run_->data()->findCharacter(run_->characterId())) {
        hero_name = hero->name;
    }

    std::string relics_text;
    for (std::size_t i = 0; i < run_->relics().size(); ++i) {
        if (i > 0) relics_text += "、";
        const auto* relic = run_->data()->findRelic(run_->relics()[i]);
        relics_text += relic != nullptr ? relic->name : run_->relics()[i];
    }
    if (relics_text.empty()) relics_text = "无";

    const auto card_names = [this](const std::vector<std::string>& ids) {
        std::string names;
        for (const auto& id : ids) {
            if (!names.empty()) names += "、";
            const auto* card = run_->data()->findCard(id);
            names += card ? card->name : id;
        }
        return names.empty() ? "无" : names;
    };

    const std::string detail =
        "冒险角色：" + hero_name + "    |    冒险种子：" + std::to_string(run_->seed()) + "\n\n" +
        "剩余生命：" + std::to_string(run_->currentHp()) + " / " + std::to_string(run_->maxHp()) +
        "    |    通关节点：" + std::to_string(run_->clearedNodes().size()) + "\n\n" +
        "最终牌组：" + std::to_string(run_->deck().size()) + " 张\n" +
        "本局获得卡牌：" + card_names(run_->addedCards()) + "\n" +
        "营地锻造卡牌：" + card_names(run_->upgradedCards()) + "\n" +
        "营地移除卡牌：" + card_names(run_->removedCards()) + "\n\n" +
        "持有遗物：" + relics_text;

    auto* detail_lbl = theme::createStyledLabel(detail, 20.0f, theme::kTextPrimary, true);
    detail_lbl->setDimensions(summary_size.width - 64.0f, summary_size.height - 48.0f);
    detail_lbl->setAlignment(cocos2d::TextHAlignment::LEFT, cocos2d::TextVAlignment::CENTER);
    summary->addChild(detail_lbl);

    auto* menu_btn = theme::createActionButton(
        "返回主菜单", cocos2d::Size(210.0f, 54.0f), theme::kPanelFillSoft, theme::kPanelBorder,
        theme::kTextPrimary, 21.0f, []() {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    menu_btn->setPosition(cocos2d::Vec2(cx - 246.0f, origin.y + 84.0f));
    addChild(menu_btn, 3);

    auto* replay_btn = theme::createActionButton(
        "同种子复盘", cocos2d::Size(210.0f, 54.0f), theme::kSteelBlueFill, theme::kGoldBorder,
        theme::kTextPrimary, 21.0f, [this]() {
            run_->replayRun();
            cocos2d::Director::getInstance()->replaceScene(MapScene::createScene(
                run_, "已按种子 " + std::to_string(run_->seed()) + " 重新开始，路线与随机项与上局一致。"));
        });
    replay_btn->setPosition(cocos2d::Vec2(cx, origin.y + 84.0f));
    addChild(replay_btn, 3);

    auto* restart_btn = theme::createActionButton(
        "新种子重开", cocos2d::Size(210.0f, 54.0f), theme::kBronzeFill, theme::kGoldBorder,
        theme::kTextGold, 21.0f, [this]() {
            const auto new_seed = adventure::AdventureRun::generateRandomSeed(run_->seed());
            run_->restartRun(new_seed);
            cocos2d::Director::getInstance()->replaceScene(MapScene::createScene(run_));
        });
    restart_btn->setPosition(cocos2d::Vec2(cx + 246.0f, origin.y + 84.0f));
    addChild(restart_btn, 3);

    return true;
}

}  // namespace ui
