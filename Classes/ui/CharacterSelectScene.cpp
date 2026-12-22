#include "ui/CharacterSelectScene.h"

#include "adventure/AdventureRun.h"
#include "ui/MainMenuScene.h"
#include "ui/MapScene.h"
#include "ui/UiTheme.h"

#include <utility>

namespace ui {

cocos2d::Scene* CharacterSelectScene::createScene(
    std::shared_ptr<const content::GameplayData> data) {
    auto* scene = new (std::nothrow) CharacterSelectScene();
    if (scene != nullptr && scene->initWithData(std::move(data))) {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool CharacterSelectScene::initWithData(std::shared_ptr<const content::GameplayData> data) {
    if (!cocos2d::Scene::init()) {
        return false;
    }

    data_ = data ? std::move(data) : std::make_shared<content::GameplayData>();
    if (!data_->characters().empty()) {
        selected_character_id_ = data_->characters().front().id;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -3);
    if (auto* bg = theme::createFullScreenBg("art/bg_battle.png", visible_size, origin)) {
        bg->setColor(cocos2d::Color3B(145, 145, 160));
        addChild(bg, -2);
    }

    auto* scrim = cocos2d::LayerGradient::create(
        cocos2d::Color4B(10, 12, 18, 220), cocos2d::Color4B(10, 12, 18, 70),
        cocos2d::Vec2(1.0f, 0.0f));
    scrim->setContentSize(visible_size);
    scrim->setPosition(origin);
    addChild(scrim, -1);

    cards_layer_ = cocos2d::Node::create();
    addChild(cards_layer_, 2);
    rebuildCards();

    status_label_ = theme::createStyledLabel("", 17.0f, theme::kTextRed, true);
    status_label_->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width * 0.5f, origin.y + 226.0f));
    addChild(status_label_, 4);

    // Top-right seed input box for deterministic seed replay
    const float seed_y = origin.y + visible_size.height - 48.0f;
    const float box_x = origin.x + visible_size.width - 278.0f;
    auto* seed_tag = theme::createStyledLabel("冒险种子", 18.0f, theme::kTextGold, true);
    seed_tag->setAnchorPoint(cocos2d::Vec2(1.0f, 0.5f));
    seed_tag->setPosition(cocos2d::Vec2(box_x - 166.0f, seed_y));
    addChild(seed_tag, 4);

    auto* seed_box = theme::createBoxNode(
        cocos2d::Size(308.0f, 44.0f), theme::kPanelFillSoft, theme::kGoldBorder);
    seed_box->setPosition(cocos2d::Vec2(box_x, seed_y));
    addChild(seed_box, 4);

    seed_label_ = theme::createStyledLabel("", 19.0f, theme::kTextSecondary, true);
    seed_label_->setPosition(cocos2d::Vec2(box_x, seed_y));
    addChild(seed_label_, 5);

    auto* clear_seed_btn = theme::createActionButton(
        "随机", cocos2d::Size(84.0f, 44.0f), theme::kPanelFill, theme::kPanelBorder,
        theme::kTextPrimary, 17.0f, [this]() {
            seed_input_.clear();
            updateSeedDisplay();
        });
    clear_seed_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 68.0f, seed_y));
    addChild(clear_seed_btn, 4);

    auto* seed_hint = theme::createStyledLabel(
        "直接用键盘输入数字种子可复盘同路线，留空则随机生成", 14.0f, theme::kTextSecondary, true);
    seed_hint->setAnchorPoint(cocos2d::Vec2(1.0f, 0.5f));
    seed_hint->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 26.0f, seed_y - 34.0f));
    addChild(seed_hint, 4);

    updateSeedDisplay();

    using Key = cocos2d::EventKeyboard::KeyCode;
    auto* keys = cocos2d::EventListenerKeyboard::create();
    keys->onKeyPressed = [this](Key key, cocos2d::Event*) {
        if (key == Key::KEY_ENTER || key == Key::KEY_KP_ENTER) {
            onStartAdventure();
            return;
        }
        if (key == Key::KEY_BACKSPACE && !seed_input_.empty()) {
            seed_input_.pop_back();
            updateSeedDisplay();
            return;
        }
        if (key == Key::KEY_DELETE) {
            seed_input_.clear();
            updateSeedDisplay();
            return;
        }
        if (seed_input_.size() < 10 && key >= Key::KEY_0 && key <= Key::KEY_9) {
            seed_input_ += static_cast<char>('0' + static_cast<int>(key) - static_cast<int>(Key::KEY_0));
            updateSeedDisplay();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);

    // Classic StS bottom-left Return and bottom-right Embark buttons
    auto* back_btn = theme::createActionButton(
        "← 返回", cocos2d::Size(190.0f, 54.0f), theme::kCrimsonFill, theme::kPanelBorder,
        theme::kTextPrimary, 22.0f, []() {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    back_btn->setPosition(cocos2d::Vec2(origin.x + 132.0f, origin.y + 68.0f));
    addChild(back_btn, 4);

    auto* start_btn = theme::createActionButton(
        "出发 ▶", cocos2d::Size(220.0f, 58.0f), theme::kBronzeFill, theme::kGoldBorder,
        theme::kTextGold, 25.0f, [this]() { onStartAdventure(); });
    start_btn->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width - 148.0f, origin.y + 68.0f));
    addChild(start_btn, 4);

    return true;
}

void CharacterSelectScene::rebuildCards() {
    if (cards_layer_ == nullptr || !data_) {
        return;
    }
    cards_layer_->removeAllChildren();

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;

    const auto* hero = data_->findCharacter(selected_character_id_);
    if (hero != nullptr) {
        // Right side: Full-size Slay-the-Spire hero showcase sprite with breathing idle animation!
        auto* hero_holder = cocos2d::Node::create();
        hero_holder->setPosition(cocos2d::Vec2(origin.x + 930.0f, origin.y + 390.0f));

        // Soft floor shadow beneath feet
        auto* shadow = cocos2d::DrawNode::create();
        shadow->drawSolidCircle(cocos2d::Vec2(0.0f, -172.0f), 110.0f, 0.0f, 28, 1.4f, 0.25f,
                                cocos2d::Color4F(0.0f, 0.0f, 0.0f, 0.55f));
        hero_holder->addChild(shadow, 0);

        if (auto* sprite = theme::createFittedSprite(
                theme::heroSpritePath(hero->id), cocos2d::Size(410.0f, 410.0f))) {
            const float base_scale = sprite->getScale();
            auto* breathe = cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                cocos2d::ScaleTo::create(1.4f, base_scale * 1.015f, base_scale * 1.03f),
                cocos2d::ScaleTo::create(1.4f, base_scale, base_scale), nullptr));
            sprite->runAction(breathe);
            hero_holder->addChild(sprite, 1);
        }
        cards_layer_->addChild(hero_holder);

        // Left side: Classic StS character stats & relic info layout
        const float left_x = origin.x + 104.0f;

        auto* name_lbl = theme::createStyledLabel(hero->name, 54.0f, theme::kTextGold, true);
        name_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
        name_lbl->setPosition(cocos2d::Vec2(left_x, origin.y + 592.0f));
        cards_layer_->addChild(name_lbl);

        // Heart icon + HP + Block retain
        if (auto* heart = theme::createFittedSprite("art/icon_heart.png", cocos2d::Size(32.0f, 32.0f))) {
            heart->setPosition(cocos2d::Vec2(left_x + 16.0f, origin.y + 528.0f));
            cards_layer_->addChild(heart);
        }
        auto* hp_lbl = theme::createStyledLabel(
            "生命：" + std::to_string(hero->maxHp) + "/" + std::to_string(hero->maxHp),
            24.0f, theme::kTextRed, true);
        hp_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
        hp_lbl->setPosition(cocos2d::Vec2(left_x + 42.0f, origin.y + 528.0f));
        cards_layer_->addChild(hp_lbl);

        if (hero->blockRetainPercent > 0) {
            if (auto* shield =
                    theme::createFittedSprite("art/icon_block.png", cocos2d::Size(30.0f, 30.0f))) {
                shield->setPosition(cocos2d::Vec2(left_x + 258.0f, origin.y + 528.0f));
                cards_layer_->addChild(shield);
            }
            auto* retain_lbl = theme::createStyledLabel(
                "回合保留格挡：" + std::to_string(hero->blockRetainPercent) + "%",
                22.0f, theme::kTextBlue, true);
            retain_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            retain_lbl->setPosition(cocos2d::Vec2(left_x + 282.0f, origin.y + 528.0f));
            cards_layer_->addChild(retain_lbl);
        } else {
            if (auto* orb = theme::createFittedSprite(
                    theme::energyOrbPath(hero->id), cocos2d::Size(32.0f, 32.0f))) {
                orb->setPosition(cocos2d::Vec2(left_x + 258.0f, origin.y + 528.0f));
                cards_layer_->addChild(orb);
            }
            auto* energy_lbl = theme::createStyledLabel(
                "基础能量：3 / 回合", 22.0f, theme::kTextGold, true);
            energy_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            energy_lbl->setPosition(cocos2d::Vec2(left_x + 282.0f, origin.y + 528.0f));
            cards_layer_->addChild(energy_lbl);
        }

        // Hero lore & playstyle description
        auto* desc_lbl = theme::createStyledLabel(hero->description, 21.0f, theme::kTextPrimary, true);
        desc_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 1.0f));
        desc_lbl->setDimensions(580.0f, 84.0f);
        desc_lbl->setPosition(cocos2d::Vec2(left_x, origin.y + 482.0f));
        cards_layer_->addChild(desc_lbl);

        // Starter relic showcase with actual relic icon!
        if (const auto* relic = data_->findRelic(hero->starterRelic)) {
            auto* relic_box = theme::createBoxNode(
                cocos2d::Size(560.0f, 96.0f), cocos2d::Color4F(0.09f, 0.10f, 0.15f, 0.85f),
                theme::kGoldBorder);
            relic_box->setPosition(cocos2d::Vec2(left_x + 280.0f, origin.y + 362.0f));
            cards_layer_->addChild(relic_box);

            if (auto* icon = theme::createFittedSprite(
                    theme::relicSpritePath(relic->id), cocos2d::Size(72.0f, 72.0f))) {
                icon->setPosition(cocos2d::Vec2(left_x + 52.0f, origin.y + 362.0f));
                cards_layer_->addChild(icon);
            }

            auto* rname = theme::createStyledLabel(
                "初始遗物：" + relic->name, 20.0f, theme::kTextGold, true);
            rname->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            rname->setPosition(cocos2d::Vec2(left_x + 104.0f, origin.y + 382.0f));
            cards_layer_->addChild(rname);

            auto* rdesc = theme::createStyledLabel(relic->description, 17.0f, theme::kTextPrimary, false);
            rdesc->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            rdesc->setDimensions(440.0f, 44.0f);
            rdesc->setPosition(cocos2d::Vec2(left_x + 104.0f, origin.y + 344.0f));
            cards_layer_->addChild(rdesc);
        }

        // Starting deck summary
        std::string deck_str = "初始牌组（" + std::to_string(hero->startingDeck().size()) +
                               " 张）：打击 ×" + std::to_string(hero->strikes) + "、防御 ×" +
                               std::to_string(hero->defends);
        for (const auto& cid : hero->signatureCards) {
            if (const auto* card = data_->findCard(cid)) {
                deck_str += "、" + card->name;
            }
        }
        auto* deck_lbl = theme::createStyledLabel(deck_str, 18.0f, theme::kTextSecondary, true);
        deck_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
        deck_lbl->setPosition(cocos2d::Vec2(left_x, origin.y + 278.0f));
        cards_layer_->addChild(deck_lbl);
    }

    // Bottom center: Classic Slay-the-Spire square character portrait buttons!
    auto* choose_lbl = theme::createStyledLabel("选择你的角色", 20.0f, theme::kTextGold, true);
    choose_lbl->setPosition(cocos2d::Vec2(cx, origin.y + 186.0f));
    cards_layer_->addChild(choose_lbl);

    const auto& heroes = data_->characters();
    const cocos2d::Size portrait_size(116.0f, 116.0f);
    const float spacing = 148.0f;
    const float start_x =
        cx - spacing * 0.5f * static_cast<float>(heroes.size() > 1 ? heroes.size() - 1 : 0);

    for (std::size_t i = 0; i < heroes.size(); ++i) {
        const auto& h = heroes[i];
        const bool selected = (h.id == selected_character_id_);

        auto* btn = cocos2d::Node::create();
        btn->setPosition(cocos2d::Vec2(start_x + spacing * static_cast<float>(i), origin.y + 104.0f));

        if (selected) {
            btn->addChild(theme::createBoxNode(
                cocos2d::Size(portrait_size.width + 12.0f, portrait_size.height + 12.0f),
                cocos2d::Color4F(0.95f, 0.78f, 0.30f, 0.4f), theme::kGoldBorder));
        }

        if (auto* img = theme::createFittedSprite(
                theme::portraitSpritePath(h.id), portrait_size)) {
            if (!selected) {
                img->setColor(cocos2d::Color3B(150, 150, 160));
            }
            btn->addChild(img, 1);
        }

        auto* cap = theme::createStyledLabel(
            h.name, 16.0f, selected ? theme::kTextGold : theme::kTextSecondary, true);
        cap->setPosition(cocos2d::Vec2(0.0f, -portrait_size.height * 0.5f - 18.0f));
        btn->addChild(cap, 2);

        const std::string hero_id = h.id;
        theme::attachCenteredClickHandler(btn, portrait_size, [this, hero_id]() {
            selected_character_id_ = hero_id;
            rebuildCards();
        });
        cards_layer_->addChild(btn, 3);
    }
}

void CharacterSelectScene::updateSeedDisplay() {
    if (seed_label_ == nullptr) {
        return;
    }
    if (seed_input_.empty()) {
        seed_label_->setString("随机生成（键入数字复盘）");
        seed_label_->setColor(theme::kTextSecondary);
    } else {
        seed_label_->setString(seed_input_ + "_");
        seed_label_->setColor(theme::kTextGold);
    }
    if (status_label_ != nullptr) {
        status_label_->setString("");
    }
}

void CharacterSelectScene::onStartAdventure() {
    auto run = std::make_shared<adventure::AdventureRun>(data_);
    std::uint32_t seed = 0;
    if (seed_input_.empty()) {
        seed = adventure::AdventureRun::generateRandomSeed();
    } else {
        const auto parsed = adventure::AdventureRun::parseSeed(seed_input_);
        if (!parsed.has_value()) {
            if (status_label_ != nullptr) {
                status_label_->setString("种子超出范围，请输入 0～4294967295 之间的数字，或点「随机」。");
            }
            return;
        }
        seed = *parsed;
    }

    if (!run->startNewRun(selected_character_id_, seed)) {
        if (status_label_ != nullptr) {
            status_label_->setString("角色初始化失败，请重新选择角色。");
        }
        return;
    }

    cocos2d::Director::getInstance()->replaceScene(MapScene::createScene(std::move(run)));
}

}  // namespace ui
