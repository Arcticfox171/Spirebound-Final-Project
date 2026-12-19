#include "ui/MainMenuScene.h"

#include "battle/BattleEngine.h"

#include <type_traits>

namespace ui {

namespace {

static_assert(std::is_default_constructible_v<battle::BattleState>,
              "BattleState must remain default constructible.");

constexpr const char* kUiFont = "Microsoft YaHei";

cocos2d::MenuItem* createMenuButton(const std::string& text,
                                    const cocos2d::Color3B& color,
                                    const cocos2d::ccMenuCallback& callback) {
    auto* label = cocos2d::Label::createWithSystemFont(text, kUiFont, 30.0f);
    label->setColor(color);
    return cocos2d::MenuItemLabel::create(label, callback);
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
    const float center_x = origin.x + visible_size.width * 0.5f;
    const float center_y = origin.y + visible_size.height * 0.5f;

    auto* background = cocos2d::LayerColor::create(cocos2d::Color4B(20, 24, 36, 255));
    addChild(background, -1);

    auto* title_label =
        cocos2d::Label::createWithSystemFont("SPIREBOUND", kUiFont, 64.0f);
    title_label->setPosition(cocos2d::Vec2(center_x, origin.y + visible_size.height * 0.74f));
    title_label->setColor(cocos2d::Color3B(236, 206, 134));
    addChild(title_label);

    auto* subtitle_label = cocos2d::Label::createWithSystemFont(
        "卡组构筑冒险 · Cocos2d-x v4 工程骨架", kUiFont, 22.0f);
    subtitle_label->setPosition(
        cocos2d::Vec2(center_x, origin.y + visible_size.height * 0.64f));
    subtitle_label->setColor(cocos2d::Color3B(176, 186, 206));
    addChild(subtitle_label);

    auto* single_player_item = createMenuButton(
        "单机冒险", cocos2d::Color3B(240, 244, 252), [this](cocos2d::Ref*) {
            setStatusMessage("单机冒险界面开发中（后续将跳转至角色选择界面）。");
        });

    auto* multiplayer_item = createMenuButton(
        "双人联机（预留入口）", cocos2d::Color3B(148, 210, 255),
        [this](cocos2d::Ref*) {
            setStatusMessage("双人联机房间入口已预留，待成员 D 接入。");
        });

    auto* exit_item = createMenuButton(
        "退出游戏", cocos2d::Color3B(235, 138, 138), [](cocos2d::Ref*) {
            cocos2d::Director::getInstance()->end();
        });

    auto* menu = cocos2d::Menu::create(single_player_item, multiplayer_item, exit_item, nullptr);
    menu->alignItemsVerticallyWithPadding(28.0f);
    menu->setPosition(cocos2d::Vec2(center_x, center_y - 36.0f));
    addChild(menu);

    status_label_ = cocos2d::Label::createWithSystemFont(
        "请选择游戏模式开始", kUiFont, 20.0f);
    status_label_->setPosition(
        cocos2d::Vec2(center_x, origin.y + visible_size.height * 0.14f));
    status_label_->setColor(cocos2d::Color3B(188, 224, 188));
    addChild(status_label_);

    return true;
}

void MainMenuScene::setStatusMessage(const std::string& message) {
    if (status_label_ != nullptr) {
        status_label_->setString(message);
    }
}

}  // namespace ui
