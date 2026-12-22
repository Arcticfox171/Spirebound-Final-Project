#include "ui/MainMenuScene.h"

#include "battle/BattleEngine.h"
#include "content/GameplayData.h"
#include "ui/CharacterSelectScene.h"
#include "ui/LanLobbyScene.h"
#include "ui/MultiplayerEntry.h"
#include "ui/UiTheme.h"

#include <memory>
#include <type_traits>

namespace ui {

namespace {

static_assert(std::is_default_constructible_v<battle::BattleState>,
              "BattleState must remain default constructible.");

cocos2d::Node* createStsMenuOption(const std::string& label_text,
                                   const cocos2d::Color3B& color,
                                   std::function<void()> on_click) {
    const cocos2d::Size hit_size(340.0f, 52.0f);
    auto* row = cocos2d::Node::create();

    auto* bar = theme::createBoxNode(hit_size, cocos2d::Color4F(0.06f, 0.08f, 0.12f, 0.62f),
                                     cocos2d::Color4F(0.76f, 0.62f, 0.30f, 0.55f));
    row->addChild(bar);

    // Draw the marker directly: the bundled Chinese font lacks the arrow glyph.
    auto* arrow = cocos2d::DrawNode::create();
    arrow->drawTriangle({-5, -7}, {-5, 7}, {6, 0}, theme::kGoldBorder);
    arrow->setPosition(cocos2d::Vec2(-142.0f, 0.0f));
    row->addChild(arrow);

    auto* text = theme::createStyledLabel(label_text, 26.0f, color, true);
    text->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    text->setPosition(cocos2d::Vec2(-116.0f, 0.0f));
    row->addChild(text);

    theme::attachCenteredClickHandler(row, hit_size, std::move(on_click));
    return row;
}

}  // namespace

cocos2d::Scene* MainMenuScene::createScene() {
    return MainMenuScene::create();
}

bool MainMenuScene::init() {
    if (!cocos2d::Scene::init()) {
        return false;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -3);
    if (auto* bg = theme::createFullScreenBg("art/bg_main_menu.png", visible_size, origin)) {
        addChild(bg, -2);
    }

    // Subtle dark gradient scrim on the left side for Slay-the-Spire menu readability
    auto* left_scrim = cocos2d::LayerGradient::create(
        cocos2d::Color4B(8, 12, 20, 200), cocos2d::Color4B(8, 12, 20, 0),
        cocos2d::Vec2(1.0f, 0.0f));
    left_scrim->setContentSize(cocos2d::Size(visible_size.width * 0.55f, visible_size.height));
    left_scrim->setPosition(origin);
    addChild(left_scrim, -1);

    // Classic StS grand bronze-gold spire logo in upper-left/center-left
    auto* title_label = theme::createStyledLabel("SPIREBOUND", 72.0f, theme::kTextGold, true);
    title_label->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    title_label->setPosition(
        cocos2d::Vec2(origin.x + 86.0f, origin.y + visible_size.height - 148.0f));
    addChild(title_label, 2);

    auto* sub_bar = cocos2d::DrawNode::create();
    sub_bar->drawLine(
        cocos2d::Vec2(origin.x + 88.0f, origin.y + visible_size.height - 192.0f),
        cocos2d::Vec2(origin.x + 510.0f, origin.y + visible_size.height - 192.0f),
        theme::kGoldBorder);
    addChild(sub_bar, 2);

    auto* subtitle_label = theme::createStyledLabel(
        "杀戮尖塔风格 · 联机卡组构筑冒险", 22.0f, theme::kTextPrimary, true);
    subtitle_label->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    subtitle_label->setPosition(
        cocos2d::Vec2(origin.x + 88.0f, origin.y + visible_size.height - 222.0f));
    addChild(subtitle_label, 2);

    // Classic Slay the Spire bottom-left vertical menu list!
    const float menu_x = origin.x + 256.0f;

    auto* single_btn = createStsMenuOption("开始游戏（单机冒险）", theme::kTextGold, []() {
        auto data = std::make_shared<content::GameplayData>();
        cocos2d::Director::getInstance()->replaceScene(
            CharacterSelectScene::createScene(std::move(data)));
    });
    single_btn->setPosition(cocos2d::Vec2(menu_x, origin.y + 306.0f));
    addChild(single_btn, 3);

    const std::string coop_label =
        MultiplayerEntry::isAvailable() ? "双人联机合作" : "双人联机（待接入）";
    auto* coop_btn = createStsMenuOption(coop_label, theme::kTextBlue, [this]() {
        if (!MultiplayerEntry::launch()) {
            setStatusMessage(
                "联机模式入口已预留（ui::MultiplayerEntry），待成员 D 接入房间与同步功能。",
                theme::kTextBlue);
        }
    });
    coop_btn->setPosition(cocos2d::Vec2(menu_x, origin.y + 236.0f));
    addChild(coop_btn, 3);

    auto* race_btn = createStsMenuOption("同种竞逐", theme::kTextGreen, openRaceLobby);
    race_btn->setPosition(cocos2d::Vec2(menu_x, origin.y + 166.0f));
    addChild(race_btn, 3);

    auto* exit_btn = createStsMenuOption("退出游戏", theme::kTextRed, []() {
        cocos2d::Director::getInstance()->end();
    });
    exit_btn->setPosition(cocos2d::Vec2(menu_x, origin.y + 96.0f));
    addChild(exit_btn, 3);

    status_label_ = theme::createStyledLabel(
        "点击「开始游戏」选择角色，挑战第一章灰烬尖塔", 16.5f, theme::kTextSecondary, true);
    status_label_->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    status_label_->setPosition(cocos2d::Vec2(origin.x + 88.0f, origin.y + 36.0f));
    addChild(status_label_, 3);

    return true;
}

void MainMenuScene::setStatusMessage(const std::string& message, const cocos2d::Color3B& color) {
    if (status_label_ != nullptr) {
        status_label_->setColor(color);
        status_label_->setString(message);
    }
}

}  // namespace ui
