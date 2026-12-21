#include "ui/MapScene.h"

#include "ui/CocosGUI.h"
#include "ui/MainMenuScene.h"
#include "ui/ResultScene.h"
#include "ui/RewardScene.h"
#include "ui/UiTheme.h"
#include "ui/battle/BattleScene.h"
#include "ui/battle/LocalBattleSession.h"

#include <cmath>
#include <string>
#include <utility>

namespace ui {

namespace {

cocos2d::Vec2 mapCanvasPosition(const adventure::MapNode& node,
                                const cocos2d::Vec2& origin,
                                const cocos2d::Size& visible_size) {
    const float left = origin.x + 170.0f;
    const float right = origin.x + visible_size.width - 170.0f;
    const float bottom = origin.y + 92.0f;
    const float top = origin.y + visible_size.height - 135.0f;
    return cocos2d::Vec2(left + (right - left) * node.normalizedX,
                         bottom + (top - bottom) * node.normalizedY);
}

std::string nodeStampPath(adventure::NodeKind kind) {
    switch (kind) {
        case adventure::NodeKind::NormalBattle:
            return "art/map_node_normal.png";
        case adventure::NodeKind::EliteBattle:
            return "art/map_node_elite.png";
        case adventure::NodeKind::BossBattle:
            return "art/map_node_boss.png";
    }
    return "art/map_node_normal.png";
}

void drawDashedInkLine(cocos2d::DrawNode* draw,
                       const cocos2d::Vec2& from,
                       const cocos2d::Vec2& to,
                       float width,
                       const cocos2d::Color4F& color) {
    const cocos2d::Vec2 delta = to - from;
    const float dist = delta.length();
    if (dist < 1.0f) {
        return;
    }
    const cocos2d::Vec2 dir = delta / dist;
    constexpr float kDashLen = 12.0f;
    constexpr float kGapLen = 10.0f;
    float pos = 44.0f;  // Start slightly outside source icon radius
    const float end = dist - 44.0f;
    while (pos < end) {
        const float seg_end = std::min(pos + kDashLen, end);
        draw->drawSegment(from + dir * pos, from + dir * seg_end, width, color);
        pos += kDashLen + kGapLen;
    }
}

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

cocos2d::Scene* MapScene::createScene(std::shared_ptr<adventure::AdventureRun> run) {
    auto* scene = new (std::nothrow) MapScene();
    if (scene != nullptr && scene->initWithRun(std::move(run))) {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool MapScene::initWithRun(std::shared_ptr<adventure::AdventureRun> run) {
    if (!cocos2d::Scene::init() || !run) {
        return false;
    }
    run_ = std::move(run);

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -3);
    if (auto* bg = theme::createFullScreenBg("art/bg_map.png", visible_size, origin)) {
        addChild(bg, -2);
    }

    buildTopHud();
    buildMapGraph();

    // Bottom parchment guide banner
    auto* footer_bg = theme::createBoxNode(
        cocos2d::Size(720.0f, 38.0f), cocos2d::Color4F(0.11f, 0.09f, 0.08f, 0.80f),
        theme::kPanelBorder);
    footer_bg->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, origin.y + 34.0f));
    addChild(footer_bg, 3);

    tip_label_ = theme::createStyledLabel(
        run_->currentNodeId() < 0
            ? "点击任意脉动发光的分支印章节点，开始第一章战斗"
            : "沿墨水虚线选择下一个可达节点（左路精英战可赢取公共遗物，或直冲顶层首领）",
        16.0f, theme::kTextGold, true);
    tip_label_->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, origin.y + 34.0f));
    addChild(tip_label_, 4);

    auto* back_btn = theme::createActionButton(
        "← 主菜单", cocos2d::Size(136.0f, 38.0f), theme::kPanelFill, theme::kPanelBorder,
        theme::kTextSecondary, 16.0f, []() {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    back_btn->setPosition(cocos2d::Vec2(origin.x + 88.0f, origin.y + 34.0f));
    addChild(back_btn, 4);

    return true;
}

void MapScene::buildTopHud() {
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float hud_y = origin.y + visible_size.height - 30.0f;

    auto* hud_bg = theme::createBoxNode(
        cocos2d::Size(visible_size.width, 60.0f), cocos2d::Color4F(0.10f, 0.11f, 0.14f, 0.96f),
        cocos2d::Color4F(0.38f, 0.34f, 0.28f, 1.0f));
    hud_bg->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, hud_y));
    addChild(hud_bg, 5);

    std::string hero_name = run_->characterId();
    if (const auto* hero = run_->data()->findCharacter(run_->characterId())) {
        hero_name = hero->name;
    }

    auto* hero_lbl = theme::createStyledLabel(
        hero_name + "  ·  " + run_->chapterTitle(), 20.0f, theme::kTextGold, true);
    hero_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    hero_lbl->setPosition(cocos2d::Vec2(origin.x + 24.0f, hud_y));
    addChild(hero_lbl, 6);

    // Heart + HP
    if (auto* heart = theme::createFittedSprite("art/icon_heart.png", cocos2d::Size(28.0f, 28.0f))) {
        heart->setPosition(cocos2d::Vec2(origin.x + 356.0f, hud_y));
        addChild(heart, 6);
    }
    auto* hp_lbl = theme::createStyledLabel(
        std::to_string(run_->currentHp()) + "/" + std::to_string(run_->maxHp()),
        20.0f, theme::kTextRed, true);
    hp_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    hp_lbl->setPosition(cocos2d::Vec2(origin.x + 376.0f, hud_y));
    addChild(hp_lbl, 6);

    // Real Relic Icons row (classic StS top relic bar!)
    float relic_x = origin.x + 510.0f;
    auto* relic_tag = theme::createStyledLabel("遗物：", 16.0f, theme::kTextSecondary, true);
    relic_tag->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    relic_tag->setPosition(cocos2d::Vec2(relic_x - 52.0f, hud_y));
    addChild(relic_tag, 6);

    for (const auto& relic_id : run_->relics()) {
        if (auto* icon = theme::createFittedSprite(
                theme::relicSpritePath(relic_id), cocos2d::Size(42.0f, 42.0f))) {
            icon->setPosition(cocos2d::Vec2(relic_x, hud_y));
            addChild(icon, 6);
        }
        const auto* relic = run_->data()->findRelic(relic_id);
        if (relic != nullptr) {
            auto* rname = theme::createStyledLabel(relic->name, 14.0f, theme::kTextBlue, true);
            rname->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            rname->setPosition(cocos2d::Vec2(relic_x + 26.0f, hud_y));
            addChild(rname, 6);
            relic_x += 128.0f;
        } else {
            relic_x += 56.0f;
        }
    }

    // Top-right Deck Icon + Count button
    const cocos2d::Size deck_btn_size(144.0f, 42.0f);
    auto* deck_btn = cocos2d::Node::create();
    deck_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 96.0f, hud_y));
    deck_btn->addChild(theme::createBoxNode(deck_btn_size, theme::kPanelFillSoft, theme::kGoldBorder));
    if (auto* deck_ico = theme::createFittedSprite("art/icon_deck.png", cocos2d::Size(32.0f, 32.0f))) {
        deck_ico->setPosition(cocos2d::Vec2(-44.0f, 0.0f));
        deck_btn->addChild(deck_ico);
    }
    auto* deck_lbl = theme::createStyledLabel(
        "牌组 " + std::to_string(run_->deck().size()), 17.0f, theme::kTextPrimary, true);
    deck_lbl->setPosition(cocos2d::Vec2(16.0f, 0.0f));
    deck_btn->addChild(deck_lbl);
    theme::attachCenteredClickHandler(deck_btn, deck_btn_size, [this]() { toggleDeckOverlay(); });
    addChild(deck_btn, 6);
}

void MapScene::buildMapGraph() {
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();

    auto* lines = cocos2d::DrawNode::create();
    addChild(lines, 1);

    for (const auto& node : run_->mapNodes()) {
        const auto from_pos = mapCanvasPosition(node, origin, visible_size);
        for (const int next_id : node.nextNodeIds) {
            const auto* target = run_->findNode(next_id);
            if (target == nullptr) {
                continue;
            }
            const auto to_pos = mapCanvasPosition(*target, origin, visible_size);
            const bool active_edge =
                (run_->currentNodeId() == node.id) && run_->canEnterNode(next_id);
            const bool cleared_edge = run_->isNodeCleared(node.id) && run_->isNodeCleared(next_id);

            cocos2d::Color4F ink_color(0.28f, 0.22f, 0.17f, 0.65f);
            float width = 2.4f;
            if (active_edge) {
                ink_color = cocos2d::Color4F(0.68f, 0.16f, 0.14f, 0.95f);
                width = 3.6f;
            } else if (cleared_edge) {
                ink_color = cocos2d::Color4F(0.55f, 0.14f, 0.14f, 0.85f);
                width = 3.0f;
            }
            drawDashedInkLine(lines, from_pos, to_pos, width, ink_color);
        }
    }

    for (const auto& node : run_->mapNodes()) {
        const auto pos = mapCanvasPosition(node, origin, visible_size);
        const bool cleared = run_->isNodeCleared(node.id);
        const bool reachable = run_->canEnterNode(node.id);
        const bool is_boss = (node.kind == adventure::NodeKind::BossBattle);
        const float stamp_dim = is_boss ? 116.0f : 78.0f;

        auto* node_root = cocos2d::Node::create();
        node_root->setPosition(pos);

        // Soft glowing ring under reachable nodes
        if (reachable) {
            auto* ring = cocos2d::DrawNode::create();
            ring->drawSolidCircle(cocos2d::Vec2::ZERO, stamp_dim * 0.62f, 0.0f, 36,
                                  cocos2d::Color4F(0.96f, 0.76f, 0.24f, 0.34f));
            ring->drawCircle(cocos2d::Vec2::ZERO, stamp_dim * 0.64f, 0.0f, 36, false,
                             cocos2d::Color4F(0.84f, 0.22f, 0.16f, 0.92f));
            node_root->addChild(ring, 0);
        }

        // Authentic StS dark-ink hand-stamped map icon
        if (auto* stamp = theme::createFittedSprite(
                nodeStampPath(node.kind), cocos2d::Size(stamp_dim, stamp_dim))) {
            if (!reachable && !cleared) {
                stamp->setOpacity(150);
            }
            if (reachable) {
                const float base = stamp->getScale();
                stamp->runAction(cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                    cocos2d::ScaleTo::create(0.7f, base * 1.12f),
                    cocos2d::ScaleTo::create(0.7f, base * 0.98f), nullptr)));
            }
            node_root->addChild(stamp, 1);
        }

        // Classic StS crimson ink circle over cleared nodes!
        if (cleared) {
            if (auto* cleared_ring = theme::createFittedSprite(
                    "art/map_cleared_ring.png", cocos2d::Size(stamp_dim + 16.0f, stamp_dim + 16.0f))) {
                node_root->addChild(cleared_ring, 2);
            }
        }

        // Clean parchment ink label beneath icon
        auto* name_lbl = theme::createStyledLabel(
            node.title + (cleared ? "（已通关）" : ""), is_boss ? 19.0f : 16.5f,
            reachable ? cocos2d::Color3B(132, 24, 22) : theme::kTextInk, false);
        name_lbl->setPosition(cocos2d::Vec2(0.0f, -stamp_dim * 0.5f - 18.0f));
        node_root->addChild(name_lbl, 3);

        auto* sub_lbl = theme::createStyledLabel(
            node.subtitle, 13.5f, cocos2d::Color3B(84, 64, 48), false);
        sub_lbl->setPosition(cocos2d::Vec2(0.0f, -stamp_dim * 0.5f - 38.0f));
        node_root->addChild(sub_lbl, 3);

        const int node_id = node.id;
        theme::attachCenteredClickHandler(
            node_root, cocos2d::Size(stamp_dim + 56.0f, stamp_dim + 48.0f), [this, node_id]() {
                if (run_->canEnterNode(node_id)) {
                    enterNode(node_id);
                } else if (tip_label_ != nullptr) {
                    tip_label_->setColor(theme::kTextRed);
                    tip_label_->setString("该节点当前不可进入，请点击脉动高亮的可达分支节点。");
                }
            });

        addChild(node_root, 2);
    }
}

void MapScene::enterNode(int node_id) {
    const auto config = run_->buildBattleConfig(node_id);
    if (!config.has_value()) {
        return;
    }

    auto session = std::make_shared<LocalBattleSession>(run_->data(), *config, 1, false);
    auto run = run_;

    auto* battle_scene = BattleScene::createScene(
        std::move(session), [run, node_id](const battle::BattleState& final_state) {
            const auto next_route = run->completeBattle(node_id, final_state);
            if (next_route == adventure::PostBattleRoute::Reward) {
                const auto offer = run->generateRewardOffer(node_id);
                cocos2d::Director::getInstance()->replaceScene(
                    RewardScene::createScene(run, offer));
            } else {
                cocos2d::Director::getInstance()->replaceScene(ResultScene::createScene(run));
            }
        });

    cocos2d::Director::getInstance()->replaceScene(battle_scene);
}

void MapScene::toggleDeckOverlay() {
    if (deck_overlay_ != nullptr) {
        deck_overlay_->removeFromParent();
        deck_overlay_ = nullptr;
        return;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    deck_overlay_ = cocos2d::Node::create();
    auto* dimmer = cocos2d::LayerColor::create(cocos2d::Color4B(6, 8, 12, 205));
    deck_overlay_->addChild(dimmer);

    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    dimmer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, dimmer);

    auto* heading = theme::createStyledLabel(
        "当前冒险牌组（共 " + std::to_string(run_->deck().size()) + " 张）", 30.0f,
        theme::kTextGold, true);
    heading->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 54.0f));
    deck_overlay_->addChild(heading, 2);

    auto* scroll = cocos2d::ui::ScrollView::create();
    scroll->setDirection(cocos2d::ui::ScrollView::Direction::VERTICAL);
    scroll->setContentSize(cocos2d::Size(1020.0f, 520.0f));
    scroll->setAnchorPoint(cocos2d::Vec2(0.5f, 0.5f));
    scroll->setPosition(cocos2d::Vec2(cx, cy - 8.0f));
    scroll->setBounceEnabled(true);

    constexpr int kCols = 5;
    constexpr float kCardScale = 0.72f;
    constexpr float kCellW = 196.0f;
    constexpr float kCellH = 264.0f;

    const auto& deck = run_->deck();
    const int rows = static_cast<int>((deck.size() + kCols - 1) / kCols);
    const float inner_h = std::max(520.0f, static_cast<float>(rows) * kCellH + 24.0f);
    scroll->setInnerContainerSize(cocos2d::Size(1020.0f, inner_h));

    for (std::size_t i = 0; i < deck.size(); ++i) {
        const auto* spec = run_->data()->findCard(deck[i]);
        if (spec == nullptr) {
            continue;
        }
        theme::CardRenderSpec render;
        render.id = spec->id;
        render.name = spec->name;
        render.description = spec->description;
        const bool is_starter_basic =
            (spec->id == "strike" || spec->id == "strike+" || spec->id == "defend" ||
             spec->id == "defend+");
        render.ownerCharacterId = is_starter_basic ? run_->characterId() : spec->characterId;
        render.cost = spec->cost;
        render.type = toBattleCardType(spec->kind);
        render.isRare = (spec->rarity == content::CardRarity::Rare);
        render.exhaust = spec->exhaust;
        render.affordable = true;

        auto* card_node = theme::createSpireCardNode(render, kCardScale);
        const int col = static_cast<int>(i % kCols);
        const int row = static_cast<int>(i / kCols);
        const float x = 112.0f + static_cast<float>(col) * kCellW;
        const float y = inner_h - 144.0f - static_cast<float>(row) * kCellH;
        card_node->setPosition(cocos2d::Vec2(x, y));
        scroll->addChild(card_node);
    }
    deck_overlay_->addChild(scroll, 2);

    auto* close_btn = theme::createActionButton(
        "返回地图", cocos2d::Size(190.0f, 46.0f), theme::kCrimsonFill, theme::kGoldBorder,
        theme::kTextPrimary, 19.0f, [this]() { toggleDeckOverlay(); });
    close_btn->setPosition(cocos2d::Vec2(cx, origin.y + 46.0f));
    deck_overlay_->addChild(close_btn, 3);

    addChild(deck_overlay_, 50);
}

}  // namespace ui
