#include "ui/MapScene.h"
#include "race/SeedRace.h"

#include "ui/UiTheme.h"

#include <algorithm>
#include <utility>

namespace ui {
namespace {

using cocos2d::Node;
using cocos2d::Size;
using cocos2d::Vec2;

Vec2 screenCenter() {
    auto* director = cocos2d::Director::getInstance();
    const auto size = director->getVisibleSize();
    return director->getVisibleOrigin() + Vec2(size.width / 2, size.height / 2);
}

Node* choicePanel(Node* parent, const std::string& caption, const std::string& title,
                  const std::string& story, const std::string& image,
                  const std::string& reward, const std::string& detail,
                  std::function<void()> cancel) {
    auto* panel = Node::create();
    panel->setPosition(screenCenter());
    parent->addChild(panel, 2);
    panel->addChild(theme::createBoxNode(Size(822, 436), {0.09f, 0.10f, 0.14f, 1},
                                         theme::kGoldBorder));
    auto* rules = cocos2d::DrawNode::create();
    for (const auto y : {-68.0f, 68.0f}) {
        rules->drawSegment({-358, y}, {358, y}, 0.8f, theme::kPanelBorder);
    }
    panel->addChild(rules);
    auto* tag = theme::createStyledLabel(caption, 16, theme::kTextGold);
    tag->setPositionY(183);
    panel->addChild(tag);
    auto* heading = theme::createStyledLabel(title, 34, theme::kTextPrimary);
    heading->setPositionY(140);
    panel->addChild(heading);
    auto* text = theme::createStyledLabel(story, 18, theme::kTextSecondary);
    text->setPositionY(95);
    panel->addChild(text);
    if (!image.empty()) {
        if (auto* icon = theme::createFittedSprite(image, Size(132, 104))) {
            icon->setPositionX(-278);
            panel->addChild(icon);
        }
    }
    auto* name = theme::createStyledLabel(reward, 23, theme::kTextGold);
    name->setPosition(65, 21);
    panel->addChild(name);
    auto* effect = theme::createStyledLabel(detail, 18, theme::kTextPrimary);
    effect->setPosition(65, -22);
    panel->addChild(effect);
    if (cancel) {
        auto* back = theme::createActionButton("返回地图", Size(150, 36), theme::kPanelFill,
                                              theme::kPanelBorder, theme::kTextSecondary, 16,
                                              std::move(cancel));
        back->setPositionY(-176);
        panel->addChild(back);
    }
    return panel;
}

void addOption(Node* panel, bool left, const std::string& text, const cocos2d::Color4F& fill,
               std::function<void()> callback) {
    const bool enabled = static_cast<bool>(callback);
    auto* button = theme::createActionButton(
        text, Size(310, 52), enabled ? fill : theme::kPanelFill,
        enabled ? theme::kGoldBorder : theme::kPanelBorder,
        enabled ? theme::kTextPrimary : theme::kTextSecondary, 19, std::move(callback));
    button->setPosition(left ? -168.0f : 168.0f, -116);
    panel->addChild(button);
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

void MapScene::openOverlay() {
    closeOverlay();
    map_scroll_->stopAutoScroll();
    overlay_ = Node::create();
    auto* dimmer = cocos2d::LayerColor::create(cocos2d::Color4B(6, 8, 12, 205));
    overlay_->addChild(dimmer);
    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, dimmer);
    addChild(overlay_, 50);
}

void MapScene::closeOverlay() {
    if (overlay_) {
        overlay_->removeFromParent();
        overlay_ = nullptr;
    }
}

void MapScene::finishChoice(bool success, const std::string& notice) {
    if (!success) {
        closeOverlay();
        tip_label_->setColor(theme::kTextRed);
        tip_label_->setString("当前无法执行这个选择，请重新查看节点。");
        return;
    }
    if (race_) race_->visit(run_->currentNodeId(), run_->currentHp());
    cocos2d::Director::getInstance()->replaceScene(createScene(run_, notice, race_));
}

void MapScene::showLift(int node_id) {
    openOverlay();
    auto* panel = choicePanel(
        overlay_, "孢子林径  ·  捷径", "旧升降梯",
        "铁索仍在转动。乘上升降梯，便会直接抵达第六层。",
        theme::enemySpritePath("guardian"), "尖塔核心  ·  守护者",
        "将跳过第 2 至 5 层的战斗、营地和奖励，进入首领战后无法折返。",
        nullptr);
    addOption(panel, true, "直达首领战", theme::kCrimsonFill, [this, node_id]() {
        closeOverlay();
        startBattle(node_id);
    });
    addOption(panel, false, "继续探索第二层", theme::kSteelBlueFill, [this]() {
        closeOverlay();
        locateNextLayer();
        tip_label_->setColor(theme::kTextGold);
        tip_label_->setString("请选择第二层的窃火暗巷或风蚀回廊。");
    });
    auto* hint = theme::createStyledLabel("选择第二层的节点后，升降梯将不再开放。", 16,
                                          theme::kTextSecondary);
    hint->setPositionY(-176);
    panel->addChild(hint);
}

void MapScene::showCamp(int node_id) {
    const int heal = run_->campRecovery();
    openOverlay();
    auto* panel = choicePanel(
        overlay_, "营 地", run_->findNode(node_id)->title,
        "风声渐息，火塘还暖。你可以休息片刻，或整理一下牌组。",
        "art/card_bandage_up.png",
        "生命 " + std::to_string(run_->currentHp()) + " / " + std::to_string(run_->maxHp()) +
            "    ·    牌组 " + std::to_string(run_->deck().size()) + " 张",
        "休息可恢复生命上限的 30%，也可以改为移除一张牌。", [this]() { closeOverlay(); });
    const std::string recovery = heal ? "恢复 " + std::to_string(heal) + " 点生命" : "保持满血";
    addOption(panel, true, "休息  ·  " + recovery, theme::kEmeraldFill,
              [this, node_id, recovery]() {
                  finishChoice(run_->restAtCamp(node_id), "营地休整完毕，" + recovery + "。");
              });
    addOption(panel, false, "选择要移除的牌", theme::kSteelBlueFill,
              [this, node_id]() { showDeck(node_id); });
}

void MapScene::showEvent(int node_id) {
    const auto offer = run_->eventOffer(node_id);
    if (!offer) return;
    openOverlay();
    const bool altar = offer->kind == adventure::EventKind::Altar;
    std::string art;
    std::string reward = "此处已经空了";
    std::string detail = "可以直接离开。";
    if (altar) {
        if (const auto* relic = run_->data()->findRelic(offer->rewardId)) {
            art = theme::relicSpritePath(relic->id);
            reward = "遗物  ·  " + relic->name;
            detail = relic->description;
        }
    } else if (const auto* card = run_->data()->findCard(offer->rewardId)) {
        art = theme::cardArtPath(card->id);
        reward = "稀有牌  ·  " + card->name + "  ·  " + std::to_string(card->cost) + " 费";
        detail = card->description;
    }

    auto* panel = choicePanel(
        overlay_, run_->findNode(node_id)->title + "  ·  当前生命 " + std::to_string(run_->currentHp()),
        altar ? "赤烬祭坛" : "旧塔藏书室",
        altar ? "石盘上的余烬忽明忽暗。献出一滴心血，便可带走供奉的遗物。"
              : "书架后藏着一本完好的手记。你可以抄录其中的招式，或靠窗小憩。",
        art, reward, detail, [this]() { closeOverlay(); });

    if (offer->canTake(run_->currentHp())) {
        const auto take = "献出 " + std::to_string(offer->hpCost) + " 点生命，装备遗物";
        addOption(panel, true, altar ? take : "将稀有牌加入牌组",
                  altar ? theme::kCrimsonFill : theme::kBronzeFill,
                  [this, node_id, reward]() {
                      finishChoice(run_->resolveEvent(node_id, adventure::EventChoice::TakeReward),
                                   "已获得" + reward);
                  });
    } else {
        addOption(panel, true, offer->rewardId.empty() ? "没有可领取的奖励" : "生命不足，须保留 1 点",
                  theme::kPanelFill, nullptr);
    }
    const auto pass = offer->recoveryOnPass > 0
                          ? "小憩  ·  恢复 " + std::to_string(offer->recoveryOnPass) + " 点生命"
                          : std::string("放弃奖励，继续前进");
    addOption(panel, false, pass, theme::kSteelBlueFill, [this, node_id, pass]() {
        finishChoice(run_->resolveEvent(node_id, adventure::EventChoice::Pass), pass);
    });
}

void MapScene::showDeck(int camp_id) {
    openOverlay();
    const bool removing = camp_id >= 0;
    const auto center = screenCenter();
    const auto& deck = run_->deck();
    overlay_->addChild(cocos2d::LayerColor::create(theme::kBgDark), 1);
    auto* rules = cocos2d::DrawNode::create();
    for (const float y : {-272.0f, 262.0f}) {
        rules->drawSegment({-504, y}, {504, y}, 0.8f, theme::kPanelBorder);
    }
    rules->setPosition(center);
    overlay_->addChild(rules, 1);
    auto* heading = theme::createStyledLabel(
        removing ? "选择一张牌，再确认移除" : "当前冒险牌组（共 " + std::to_string(deck.size()) + " 张）",
        28, theme::kTextGold);
    heading->setPosition(center + Vec2(0, 308));
    overlay_->addChild(heading, 2);

    auto* scroll = cocos2d::ui::ScrollView::create();
    scroll->setContentSize(Size(1020, 520));
    scroll->setAnchorPoint(Vec2(0.5f, 0.5f));
    scroll->setPosition(center + Vec2(0, -6));
    overlay_->addChild(scroll, 2);

    constexpr int kCols = 5;
    constexpr float kCardScale = 0.70f;
    constexpr float kCardW = 240.0f * kCardScale;
    constexpr float kCardH = 340.0f * kCardScale;
    constexpr float kCellW = 196.0f;
    constexpr float kCellH = 256.0f;

    std::vector<cocos2d::Rect> cells(deck.size());
    const int rows = static_cast<int>((deck.size() + kCols - 1) / kCols);
    const float inner_h = std::max(520.0f, static_cast<float>(rows) * kCellH + 8.0f);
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
        const float y = inner_h - 4.0f - (static_cast<float>(row) + 0.5f) * kCellH;
        card_node->setPosition(cocos2d::Vec2(x, y));
        scroll->addChild(card_node, 1);
        cells[i] = cocos2d::Rect(x - kCardW / 2, y - kCardH / 2, kCardW, kCardH);
    }

    if (removing) {
        auto* highlight = theme::createBoxNode(Size(kCardW + 10, kCardH + 10), theme::kBronzeFill,
                                               theme::kGoldBorder);
        highlight->setVisible(false);
        scroll->addChild(highlight);
        auto* selected_name = theme::createStyledLabel("尚未选牌", 18, theme::kTextGold);
        selected_name->setPosition(center + Vec2(0, -314));
        overlay_->addChild(selected_name, 3);

        selected_card_.reset();
        auto* confirm = theme::createActionButton(
            "确认移除", Size(190, 46), theme::kCrimsonFill, theme::kGoldBorder, theme::kTextPrimary,
            19, [this, camp_id]() {
                if (!selected_card_ || *selected_card_ >= run_->deck().size()) return;
                const auto* card = run_->data()->findCard(run_->deck()[*selected_card_]);
                if (card) {
                    finishChoice(run_->removeCardAtCamp(camp_id, *selected_card_),
                                 "已从牌组移除一张「" + card->name + "」。");
                }
            });
        confirm->setPosition(center + Vec2(250, -314));
        confirm->setVisible(false);
        overlay_->addChild(confirm, 3);
        bindScroll(scroll, [this, cells = std::move(cells), confirm, selected_name, highlight](
                               const Vec2& tap) {
            for (std::size_t i = 0; i < cells.size(); ++i) {
                if (!cells[i].containsPoint(tap)) continue;
                const auto* card = run_->data()->findCard(run_->deck()[i]);
                if (!card) return;
                selected_card_ = i;
                highlight->setPosition(cells[i].getMidX(), cells[i].getMidY());
                highlight->setVisible(true);
                selected_name->setString("已选「" + card->name + "」");
                confirm->setVisible(true);
                return;
            }
        });
    } else {
        bindScroll(scroll);
    }
    scroll->jumpToTop();
    auto* back = theme::createActionButton(
        removing ? "返回营地" : "返回地图", Size(190, 46), theme::kPanelFillSoft, theme::kGoldBorder,
        theme::kTextPrimary, 19, [this, camp_id]() {
            if (camp_id >= 0) showCamp(camp_id);
            else closeOverlay();
        });
    back->setPosition(center + Vec2(removing ? -250.0f : 0.0f, -314));
    overlay_->addChild(back, 3);
}

}  // namespace ui
