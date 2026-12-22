#include "ui/MapScene.h"

#include "ui/MainMenuScene.h"
#include "ui/ResultScene.h"
#include "ui/RewardScene.h"
#include "ui/RaceView.h"
#include "ui/UiTheme.h"
#include "ui/battle/BattleScene.h"
#include "ui/battle/LocalBattleSession.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace ui {
namespace {

using adventure::NodeKind;
using cocos2d::Color3B;
using cocos2d::Color4F;
using cocos2d::Size;
using cocos2d::Vec2;
using cocos2d::ui::ScrollView;

// Lay the chapter out left to right, preserving the order of branches on each floor.
float floorX(int layer, float width) {
    return 130.0f + (width - 260.0f) * layer / (adventure::AdventureRun::kLayerCount - 1);
}

Vec2 mapPosition(const adventure::MapNode& node, const Size& size) {
    return Vec2(floorX(node.layer, size.width),
                size.height * 0.5f + 8.0f + (0.5f - node.normalizedX) * 590.0f);
}

cocos2d::Node* mapStamp(NodeKind kind) {
    if (kind == NodeKind::Event) {
        auto* diamond = cocos2d::DrawNode::create();
        const Vec2 corners[] = {{0, 32}, {26, 0}, {0, -32}, {-26, 0}};
        diamond->drawPolygon(corners, 4, Color4F(0.96f, 0.84f, 0.56f, 0.7f), 2.0f,
                             Color4F(0.24f, 0.14f, 0.09f, 1));
        diamond->addChild(theme::createStyledLabel("?", 38, theme::kTextInk, false));
        return diamond;
    }
    if (kind == NodeKind::Camp) {
        auto* fire = cocos2d::DrawNode::create();
        const Color4F ink(0.22f, 0.14f, 0.08f, 1);
        fire->drawSegment({-22, -24}, {22, -14}, 3.6f, ink);
        fire->drawSegment({-22, -14}, {22, -24}, 3.6f, ink);
        const Vec2 flame[] = {{-1, 31}, {-15, 4}, {-10, -7}, {0, -11}, {11, -7}, {15, 4}};
        fire->drawPolygon(flame, 6, Color4F(0.80f, 0.24f, 0.07f, 1), 2.0f, ink);
        fire->drawTriangle({-7, -5}, {7, -5}, {1, 12}, Color4F(1, 0.83f, 0.30f, 1));
        return fire;
    }
    const auto path = kind == NodeKind::BossBattle ? "art/map_node_boss.png"
                    : kind == NodeKind::EliteBattle ? "art/map_node_elite.png"
                                                    : "art/map_node_normal.png";
    const float dim = kind == NodeKind::BossBattle ? 96.0f : 76.0f;
    return theme::createFittedSprite(path, Size(dim, dim));
}

void drawTrail(cocos2d::DrawNode* draw, const Vec2& from, const Vec2& to,
               bool active, bool cleared, bool boss) {
    const auto color = active ? Color4F(0.71f, 0.16f, 0.09f, 0.95f)
                     : cleared ? Color4F(0.53f, 0.17f, 0.10f, 0.84f)
                               : Color4F(0.34f, 0.22f, 0.14f, 0.47f);
    // Turn between columns so even steep branches clear the labels under each stamp.
    const Vec2 start = from + Vec2(44, 0);
    const Vec2 end = to - Vec2(boss ? 56 : 46, 0);
    const auto point = [&](float t) {
        return start + Vec2((end.x - start.x) * t, (end.y - start.y) * t * t * (3 - 2 * t));
    };
    const int dashes = static_cast<int>(start.distance(end) / 14);
    for (int i = 0; i < dashes; ++i) {
        draw->drawSegment(point(static_cast<float>(i) / dashes), point((i + 0.5f) / dashes),
                          active ? 2.8f : 1.8f, color);
    }
    if (active) {
        draw->drawTriangle(end + Vec2(4, 0), end - Vec2(6, 6), end - Vec2(6, -6), color);
    }
}

cocos2d::Node* mapStampWithLabels(const adventure::MapNode& node, bool reachable,
                                  bool cleared, bool current) {
    auto* root = cocos2d::Node::create();
    const bool boss = node.kind == NodeKind::BossBattle;
    const float radius = boss ? 51.0f : 39.0f;
    if (reachable) {
        auto* ring = cocos2d::DrawNode::create();
        ring->drawSolidCircle(Vec2::ZERO, radius, 0, 60, Color4F(1, 0.76f, 0.24f, 0.48f));
        ring->drawCircle(Vec2::ZERO, radius, 0, 60, false, Color4F(0.78f, 0.19f, 0.10f, 1));
        ring->drawCircle(Vec2::ZERO, radius - 3, 0, 60, false, Color4F(0.78f, 0.19f, 0.10f, 0.55f));
        root->addChild(ring);
    }
    if (auto* stamp = mapStamp(node.kind)) {
        if (reachable) {
            const float scale = stamp->getScale();
            stamp->runAction(cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                cocos2d::ScaleTo::create(0.75f, scale * 1.10f),
                cocos2d::ScaleTo::create(0.75f, scale), nullptr)));
        } else if (!cleared) {
            stamp->setCascadeOpacityEnabled(true);
            stamp->setOpacity(156);
        }
        root->addChild(stamp, 1);
    }
    if (cleared) {
        if (auto* ring = theme::createFittedSprite("art/map_cleared_ring.png",
                                                  Size(radius * 2.2f, radius * 2.2f))) {
            root->addChild(ring, 2);
        }
    }

    const auto name = node.title + (current ? " · 所在地" : cleared ? " · 已过" : "");
    auto* title = theme::createStyledLabel(name, boss ? 21 : 18,
        reachable || current ? Color3B(144, 31, 19) : theme::kTextInk, false);
    title->setPositionY(-radius - 13);
    root->addChild(title, 3);
    auto* subtitle = theme::createStyledLabel(node.subtitle, 14, Color3B(85, 61, 38), false);
    subtitle->setPositionY(-radius - 34);
    root->addChild(subtitle, 3);
    return root;
}

}  // namespace

cocos2d::Scene* MapScene::createScene(std::shared_ptr<adventure::AdventureRun> run,
                                       const std::string& notice,
                                       std::shared_ptr<race::Room> race) {
    auto* scene = new (std::nothrow) MapScene();
    if (scene) scene->race_ = std::move(race);
    if (scene != nullptr && scene->initWithRun(std::move(run))) {
        if (!notice.empty()) scene->tip_label_->setString(notice);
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
    if (race_) attachRaceHud(this, race_, {948, 690});

    auto* footer = theme::createBoxNode(
        Size(visible_size.width, 64), Color4F(0.10f, 0.09f, 0.10f, 0.96f), theme::kPanelBorder);
    footer->setPosition(origin + Vec2(visible_size.width / 2, 32));
    addChild(footer, 3);

    auto* progress = theme::createStyledLabel(
        "第 " + std::to_string(nextLayer() + 1) + " / " +
            std::to_string(adventure::AdventureRun::kLayerCount) + " 层  ·  种子 " +
            std::to_string(run_->seed()),
        18, theme::kTextGold);
    progress->setAnchorPoint(Vec2(0.0f, 0.5f));
    progress->setPosition(origin + Vec2(176, 34));
    addChild(progress, 4);
    tip_label_ = theme::createStyledLabel(
        "从左向右探索  ·  点击金色印记前进", 17, theme::kTextPrimary);
    tip_label_->setPosition(origin + Vec2(visible_size.width / 2 + 88, 34));
    addChild(tip_label_, 4);

    auto* back_btn = theme::createActionButton(
        race_ ? "退出至主菜单" : "← 主菜单",
        cocos2d::Size(136.0f, 38.0f), theme::kPanelFill, theme::kPanelBorder,
        theme::kTextSecondary, 16.0f, [this]() {
            if (race_) race_->leave();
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
        if (relic != nullptr && (!race_ || run_->relics().size() <= 2)) {
            auto* rname = theme::createStyledLabel(relic->name, 14.0f, theme::kTextBlue, true);
            rname->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            rname->setPosition(cocos2d::Vec2(relic_x + 26.0f, hud_y));
            addChild(rname, 6);
            relic_x += race_ ? 104.0f : 128.0f;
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
    theme::attachCenteredClickHandler(deck_btn, deck_btn_size, [this]() { showDeck(); });
    addChild(deck_btn, 6);
}

void MapScene::bindScroll(ScrollView* scroll, std::function<void(const Vec2&)> on_tap) {
    scroll->setDirection(ScrollView::Direction::VERTICAL);
    scroll->setBounceEnabled(false);
    scroll->setScrollBarColor(Color3B(119, 74, 34));
    scroll->setScrollBarWidth(5);
    scroll->setScrollBarAutoHideEnabled(false);

    // One gesture owner covers the clipped viewport, including stamps and cards.
    // A drag that returns to its origin must still never count as a click.
    if (on_tap) {
        using TouchType = cocos2d::ui::Widget::TouchEventType;
        scroll->addTouchEventListener(
            [scroll, tap = std::move(on_tap), moved = false](cocos2d::Ref*, TouchType type) mutable {
                const auto& start = scroll->getTouchBeganPosition();
                if (type == TouchType::BEGAN) {
                    moved = false;
                } else if (type == TouchType::MOVED) {
                    moved = moved || start.distance(scroll->getTouchMovePosition()) > 9.0f;
                } else if (type == TouchType::ENDED && !moved &&
                           start.distance(scroll->getTouchEndPosition()) <= 9.0f) {
                    tap(scroll->getInnerContainer()->convertToNodeSpace(scroll->getTouchEndPosition()));
                }
            });
    }

    auto* mouse = cocos2d::EventListenerMouse::create();
    mouse->onMouseScroll = [this, scroll](cocos2d::EventMouse* event) {
        if (scroll->getParent() != overlay_) {
            return;
        }
        const float range = scroll->getInnerContainerSize().height - scroll->getContentSize().height;
        if (range > 0) {
            scroll->stopAutoScroll();
            constexpr float kWheelStep = 72.0f;
            const float percent = scroll->getScrolledPercentVertical() +
                                  event->getScrollY() * kWheelStep * 100.0f / range;
            scroll->jumpToPercentVertical(std::clamp(percent, 0.0f, 100.0f));
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, scroll);
}

int MapScene::nextLayer() const {
    const auto* current = run_->findNode(run_->currentNodeId());
    return current ? current->layer + 1 : 0;
}

void MapScene::buildMapGraph() {
    const auto size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    auto* board = cocos2d::Node::create();
    board->setPosition(origin);
    addChild(board, 1);
    auto* trails = cocos2d::DrawNode::create();
    board->addChild(trails);
    for (int i = 0; i < adventure::AdventureRun::kLayerCount; ++i) {
        const float x = floorX(i, size.width);
        const float y = size.height - 96;
        const bool next = i == nextLayer();
        auto* label = theme::createStyledLabel("第 " + std::to_string(i + 1) + " 层", 18,
                                              next ? Color3B(144, 31, 19) : theme::kTextInk, false);
        label->setPosition(x, y);
        board->addChild(label);
        trails->drawSegment({x - 36, y - 18}, {x + 36, y - 18}, next ? 2.0f : 0.8f,
                            next ? Color4F(0.71f, 0.16f, 0.09f, 1) : Color4F(0.40f, 0.24f, 0.14f, 0.55f));
    }

    int lift_target = -1;
    for (const auto& node : run_->mapNodes()) {
        const bool current = run_->currentNodeId() == node.id;
        for (const int next_id : node.nextNodeIds) {
            const auto* target = run_->findNode(next_id);
            if (!target) continue;
            // Show the lift separately so it doesn't cross four floors of trails.
            if (target->layer > node.layer + 1) {
                if (current && run_->canEnterNode(next_id)) lift_target = next_id;
                continue;
            }
            drawTrail(trails, mapPosition(node, size), mapPosition(*target, size),
                      current && run_->canEnterNode(next_id),
                      run_->isNodeCleared(node.id) && run_->isNodeCleared(next_id),
                      target->kind == NodeKind::BossBattle);
        }
        auto* stamp = mapStampWithLabels(node, run_->canEnterNode(node.id),
                                        run_->isNodeCleared(node.id), current);
        stamp->setPosition(mapPosition(node, size));
        board->addChild(stamp, 2);
        // Include both captions in the hit area without overlapping adjacent floors.
        auto* hit = cocos2d::Node::create();
        hit->setPositionY(-19);
        stamp->addChild(hit);
        theme::attachCenteredClickHandler(hit, Size(184, 140), [this, id = node.id]() {
            if (!overlay_) enterNode(id);
        });
    }
    if (lift_target >= 0) {
        auto* lift = theme::createActionButton(
            "升降梯 · 直达首领", Size(182, 38), theme::kCrimsonFill, theme::kGoldBorder,
            theme::kTextPrimary, 16, [this, lift_target]() { enterNode(lift_target); });
        lift->setPosition(origin + Vec2(size.width - 116, 34));
        addChild(lift, 4);
    }
}

void MapScene::enterNode(int node_id) {
    const auto* node = run_->findNode(node_id);
    if (!node || !run_->canEnterNode(node_id)) {
        tip_label_->setColor(theme::kTextRed);
        tip_label_->setString("此处无法进入，请选择带金色印记的节点。");
        return;
    }

    const auto* current = run_->findNode(run_->currentNodeId());
    if (node->kind == NodeKind::Camp) {
        showCamp(node_id);
    } else if (node->kind == NodeKind::Event) {
        showEvent(node_id);
    } else if (current && node->layer > current->layer + 1) {
        showLift(node_id);
    } else {
        startBattle(node_id);
    }
}

void MapScene::startBattle(int node_id) {
    const auto show_error = [this](const std::string& reason) {
        tip_label_->setColor(theme::kTextRed);
        tip_label_->setString("无法进入战斗：" + reason);
    };
    const auto config = run_->buildBattleConfig(node_id);
    if (!config.has_value()) {
        show_error("该节点当前不可进入。");
        return;
    }

    auto session = std::make_shared<LocalBattleSession>(run_->data(), *config, 1, false);
    if (!session->startupStatus().succeeded()) {
        show_error(session->startupStatus().message);
        return;
    }
    auto run = run_;

    auto* battle_scene = BattleScene::createScene(
        session, [run, node_id, session, race = race_](const battle::BattleState& final_state) {
            const auto next_route = run->completeBattle(node_id, final_state);
            if (race && next_route != adventure::PostBattleRoute::Invalid)
                race->finishFight(final_state, session->getLog());
            if (next_route == adventure::PostBattleRoute::Reward) {
                const auto offer = run->generateRewardOffer(node_id);
                cocos2d::Director::getInstance()->replaceScene(
                    RewardScene::createScene(run, offer, race));
            } else if (next_route == adventure::PostBattleRoute::Invalid) {
                cocos2d::Director::getInstance()->replaceScene(
                    MapScene::createScene(run, "战斗结果无效，请重新选择路线。", race));
            } else if (race && !race->solo()) {
                cocos2d::Director::getInstance()->replaceScene(createRaceResult(run, race));
            } else {
                cocos2d::Director::getInstance()->replaceScene(ResultScene::createScene(run));
            }
        }, race_ != nullptr);

    if (battle_scene == nullptr) {
        show_error("战斗场景初始化失败。");
        return;
    }
    if (race_) {
        race_->enterFight(node_id, run_->currentHp());
        attachRaceHud(battle_scene, race_, {772, 692}, session);
    }
    cocos2d::Director::getInstance()->replaceScene(battle_scene);
}

}  // namespace ui
