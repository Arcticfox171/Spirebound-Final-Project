#include "ui/RewardScene.h"

#include "ui/MapScene.h"
#include "ui/RaceView.h"
#include "ui/UiTheme.h"

#include <string>
#include <utility>

namespace ui {

namespace {

battle::CardType toBattleCardType(content::CardSpec::Kind kind) {
    switch (kind) {
        case content::CardSpec::Kind::Attack:
            return battle::CardType::Attack;
        case content::CardSpec::Kind::Skill:
            return battle::CardType::Skill;
        case content::CardSpec::Kind::Power:
            return battle::CardType::Power;
    }
    return battle::CardType::Skill;
}

}  // namespace

cocos2d::Scene* RewardScene::createScene(std::shared_ptr<adventure::AdventureRun> run,
                                         adventure::RewardOffer offer,
                                         std::shared_ptr<race::Room> race) {
    auto* scene = new (std::nothrow) RewardScene();
    if (scene) scene->race_ = std::move(race);
    if (scene != nullptr && scene->initWithOffer(std::move(run), std::move(offer))) {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool RewardScene::initWithOffer(std::shared_ptr<adventure::AdventureRun> run,
                                adventure::RewardOffer offer) {
    if (!cocos2d::Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);
    offer_ = std::move(offer);
    if (race_) attachRaceHud(this, race_, {1100, 658});

    const content::Relic* gained_relic = nullptr;
    if (offer_.relicReward.has_value()) {
        if (run_->claimRewardRelic(*offer_.relicReward)) {
            gained_relic = run_->data()->findRelic(*offer_.relicReward);
        }
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -3);
    if (auto* bg = theme::createFullScreenBg("art/bg_battle.png", visible_size, origin)) {
        bg->setColor(cocos2d::Color3B(110, 110, 125));
        addChild(bg, -2);
    }
    addChild(cocos2d::LayerColor::create(cocos2d::Color4B(8, 10, 16, 145)), -1);

    // Classic StS golden reward header ribbon
    auto* header_bg = theme::createBoxNode(
        cocos2d::Size(540.0f, 58.0f), cocos2d::Color4F(0.18f, 0.14f, 0.10f, 0.94f),
        theme::kGoldBorder);
    header_bg->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 62.0f));
    addChild(header_bg, 1);

    auto* title = theme::createStyledLabel("选择一张奖励牌", 32.0f, theme::kTextGold, true);
    title->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 62.0f));
    addChild(title, 2);

    auto* subtitle = theme::createStyledLabel(
        "战斗胜利！剩余生命 " + std::to_string(run_->currentHp()) + "/" +
            std::to_string(run_->maxHp()) + "  ·  所选卡牌将加入后续战斗与首领战牌组",
        17.5f, theme::kTextSecondary, true);
    subtitle->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 112.0f));
    addChild(subtitle, 2);

    if (gained_relic != nullptr) {
        const cocos2d::Size banner_size(760.0f, 66.0f);
        auto* relic_banner = cocos2d::Node::create();
        relic_banner->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 166.0f));
        relic_banner->addChild(theme::createBoxNode(
            banner_size, cocos2d::Color4F(0.22f, 0.15f, 0.30f, 0.94f), theme::kGoldBorder));
        if (auto* ico = theme::createFittedSprite(
                theme::relicSpritePath(gained_relic->id), cocos2d::Size(52.0f, 52.0f))) {
            ico->setPosition(cocos2d::Vec2(-banner_size.width * 0.5f + 44.0f, 0.0f));
            relic_banner->addChild(ico);
        }
        auto* relic_lbl = theme::createStyledLabel(
            "精英奖励 · 已装备遗物【" + gained_relic->name + "】：" + gained_relic->description,
            17.0f, theme::kTextGold, true);
        relic_lbl->setPosition(cocos2d::Vec2(24.0f, 0.0f));
        relic_banner->addChild(relic_lbl);
        addChild(relic_banner, 2);
    }

    // 3 authentic Slay-the-Spire full-size cards side by side!
    const float card_scale = 0.96f;
    const cocos2d::Size hit_size(240.0f, 340.0f);
    const float spacing = 290.0f;
    const std::size_t count = offer_.cardChoices.size();
    const float start_x =
        cx - spacing * 0.5f * static_cast<float>(count > 1 ? count - 1 : 0);
    const float cards_y = gained_relic != nullptr ? cy - 42.0f : cy - 12.0f;

    auto* tip = theme::EffectTip::create();
    tip->useSideMargin(start_x - origin.x - hit_size.width * card_scale / 2);
    addChild(tip, 5);
    for (std::size_t i = 0; i < count; ++i) {
        const std::string& card_id = offer_.cardChoices[i];
        const auto* spec = run_->data()->findCard(card_id);
        if (spec == nullptr) {
            continue;
        }

        theme::CardRenderSpec render;
        render.id = spec->id;
        render.name = spec->name;
        render.description = spec->description;
        render.ownerCharacterId =
            spec->characterId.empty() ? "" : spec->characterId;
        render.cost = spec->cost;
        render.type = toBattleCardType(spec->kind);
        render.isRare = (spec->rarity == content::CardRarity::Rare);
        render.exhaust = spec->exhaust;
        render.affordable = true;

        auto* card_node = theme::createSpireCardNode(render, card_scale, tip);
        card_node->setPosition(cocos2d::Vec2(start_x + spacing * static_cast<float>(i), cards_y));

        const std::string chosen_id = card_id;
        theme::attachCenteredClickHandler(card_node, hit_size, [this, chosen_id]() {
            run_->claimRewardCard(chosen_id);
            cocos2d::Director::getInstance()->replaceScene(MapScene::createScene(run_, {}, race_));
        });

        addChild(card_node, 3);
    }

    auto* skip_btn = theme::createActionButton(
        "跳过卡牌", cocos2d::Size(200.0f, 46.0f), theme::kCrimsonFill, theme::kPanelBorder,
        theme::kTextPrimary, 19.0f, [this]() {
            cocos2d::Director::getInstance()->replaceScene(MapScene::createScene(run_, {}, race_));
        });
    skip_btn->setPosition(cocos2d::Vec2(cx, origin.y + 52.0f));
    addChild(skip_btn, 4);

    return true;
}

}  // namespace ui
