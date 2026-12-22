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

void addPanelButton(Node* panel, float x, float width, const std::string& text,
                    const cocos2d::Color4F& fill, std::function<void()> callback) {
    const bool enabled = static_cast<bool>(callback);
    auto* button = theme::createActionButton(
        text, Size(width, 52), enabled ? fill : theme::kPanelFill,
        enabled ? theme::kGoldBorder : theme::kPanelBorder,
        enabled ? theme::kTextPrimary : theme::kTextSecondary, 19, std::move(callback));
    button->setPosition(x, -116);
    panel->addChild(button);
}

void addOption(Node* panel, bool left, const std::string& text, const cocos2d::Color4F& fill,
               std::function<void()> callback) {
    addPanelButton(panel, left ? -168.0f : 168.0f, 310, text, fill, std::move(callback));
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

Node* deckCard(const content::CardSpec& spec, const std::string& hero, float scale,
               theme::EffectTip* tip, Node* viewport = nullptr) {
    theme::CardRenderSpec render;
    render.id = spec.id;
    render.name = spec.name;
    render.description = spec.description;
    render.ownerCharacterId = spec.rarity == content::CardRarity::Basic ? hero : spec.characterId;
    render.cost = spec.cost;
    render.type = toBattleCardType(spec.kind);
    render.isRare = spec.rarity == content::CardRarity::Rare;
    render.exhaust = spec.exhaust;
    return theme::createSpireCardNode(render, scale, tip, viewport);
}

}  // namespace

void MapScene::openOverlay() {
    closeOverlay();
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
        // ScrollView::onTouchEnded still runs release logic after our tap replaces the overlay.
        overlay_->retain();
        overlay_->autorelease();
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
    const auto* current = run_->findNode(run_->currentNodeId());
    const std::string caption = (current ? current->title : std::string("入口")) + "  ·  捷径";
    auto* panel = choicePanel(
        overlay_, caption, "旧升降梯",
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
        tip_label_->setColor(theme::kTextGold);
        tip_label_->setString("请选择第二层带金色印记的节点继续探索。");
    });
    auto* hint = theme::createStyledLabel("选择第二层的节点后，升降梯将不再开放。", 16,
                                          theme::kTextSecondary);
    hint->setPositionY(-176);
    panel->addChild(hint);
}

void MapScene::showCamp(int node_id) {
    const int heal = run_->campRecovery();
    const auto& deck = run_->deck();
    bool can_upgrade = false;
    for (std::size_t i = 0; i < deck.size(); ++i) {
        if (run_->previewCampUpgrade(node_id, i)) {
            can_upgrade = true;
            break;
        }
    }
    openOverlay();
    auto* panel = choicePanel(
        overlay_, "营 地", run_->findNode(node_id)->title,
        "火塘旁有一座尚温的锻炉。每处营地只能选择一项行动。",
        "art/card_bandage_up.png",
        "生命 " + std::to_string(run_->currentHp()) + " / " + std::to_string(run_->maxHp()) +
            "    ·    牌组 " + std::to_string(deck.size()) + " 张",
        "休息恢复生命上限的 30%，也可锻造或移除一张牌。", [this]() { closeOverlay(); });
    const std::string recovery = heal ? "恢复 " + std::to_string(heal) + " 点生命" : "保持满血";
    addPanelButton(panel, -246, 226, "休息  ·  " + recovery, theme::kEmeraldFill,
                   [this, node_id, recovery]() {
                       finishChoice(run_->restAtCamp(node_id), "营地休整完毕，" + recovery + "。");
                   });
    if (can_upgrade) {
        addPanelButton(panel, 0, 226, "锻造卡牌", theme::kBronzeFill,
                       [this, node_id]() { showDeck(DeckMode::Upgrade, node_id); });
    } else {
        addPanelButton(panel, 0, 226, "没有可锻造的牌", theme::kPanelFill, nullptr);
    }
    addPanelButton(panel, 246, 226, "移除卡牌", theme::kSteelBlueFill,
                   [this, node_id]() { showDeck(DeckMode::Remove, node_id); });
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
        reward = "稀有牌  ·  " + card->name + "  ·  " + std::to_string(card->cost) + " 点能量";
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

void MapScene::showDeck(DeckMode mode, int camp_id, float scroll_percent) {
    openOverlay();
    const bool removing = mode == DeckMode::Remove;
    const bool upgrading = mode == DeckMode::Upgrade;
    const auto center = screenCenter();
    const auto& deck = run_->deck();
    overlay_->addChild(cocos2d::LayerColor::create(theme::kBgDark), 1);
    auto* rules = cocos2d::DrawNode::create();
    for (const float y : {-272.0f, 262.0f}) {
        rules->drawSegment({-504, y}, {504, y}, 0.8f, theme::kPanelBorder);
    }
    rules->setPosition(center);
    overlay_->addChild(rules, 1);
    std::string title = "当前冒险牌组（共 " + std::to_string(deck.size()) + " 张）";
    if (removing) title = "选择一张牌，再确认移除";
    if (upgrading) title = "选择一张牌，预览锻造效果";
    auto* heading = theme::createStyledLabel(title, 28, theme::kTextGold);
    heading->setPosition(center + Vec2(0, 308));
    overlay_->addChild(heading, 2);

    auto* scroll = cocos2d::ui::ScrollView::create();
    scroll->setContentSize(Size(1020, 520));
    scroll->setAnchorPoint(Vec2(0.5f, 0.5f));
    scroll->setPosition(center + Vec2(0, -6));
    overlay_->addChild(scroll, 2);
    auto* tip = theme::EffectTip::create();
    overlay_->addChild(tip, 5);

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
        auto* card_node = deckCard(*spec, run_->characterId(), kCardScale, tip, scroll);
        const int col = static_cast<int>(i % kCols);
        const int row = static_cast<int>(i / kCols);
        const float x = 112.0f + static_cast<float>(col) * kCellW;
        const float y = inner_h - 4.0f - (static_cast<float>(row) + 0.5f) * kCellH;
        card_node->setPosition(cocos2d::Vec2(x, y));
        scroll->addChild(card_node, 1);
        if (upgrading && !run_->previewCampUpgrade(camp_id, i)) {
            auto* badge = theme::createBoxNode(Size(kCardW, 38), theme::kPanelFill,
                                               theme::kPanelBorder);
            badge->addChild(theme::createStyledLabel("已锻造", 18, theme::kTextGreen));
            badge->setPosition(x, y);
            scroll->addChild(badge, 2);
            continue;
        }
        cells[i] = cocos2d::Rect(x - kCardW / 2, y - kCardH / 2, kCardW, kCardH);
    }

    if (upgrading) {
        bindScroll(scroll, [this, camp_id, scroll, cells = std::move(cells)](const Vec2& tap) {
            for (std::size_t i = 0; i < cells.size(); ++i) {
                if (!cells[i].containsPoint(tap)) continue;
                const bool scrollable = scroll->getInnerContainerSize().height >
                                        scroll->getContentSize().height;
                showUpgradePreview(camp_id, i, scrollable ? scroll->getScrolledPercentVertical() : 0);
                return;
            }
        });
    } else if (removing) {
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
    scroll->jumpToPercentVertical(std::clamp(scroll_percent, 0.0f, 100.0f));
    auto* back = theme::createActionButton(
        mode == DeckMode::View ? "返回地图" : "返回营地", Size(190, 46), theme::kPanelFillSoft,
        theme::kGoldBorder, theme::kTextPrimary, 19, [this, camp_id]() {
            if (camp_id >= 0) showCamp(camp_id);
            else closeOverlay();
        });
    back->setPosition(center + Vec2(removing ? -250.0f : 0.0f, -314));
    overlay_->addChild(back, 3);
}

void MapScene::showUpgradePreview(int camp_id, std::size_t deck_index, float scroll_percent) {
    const auto* upgrade = run_->previewCampUpgrade(camp_id, deck_index);
    if (!upgrade) return;
    const auto* original = run_->data()->findCard(run_->deck()[deck_index]);
    if (!original) return;

    openOverlay();
    auto* panel = Node::create();
    panel->setPosition(screenCenter());
    overlay_->addChild(panel, 2);
    panel->addChild(theme::createBoxNode(Size(832, 612), {0.09f, 0.10f, 0.14f, 1},
                                         theme::kGoldBorder));
    auto* title = theme::createStyledLabel("锻造预览", 32, theme::kTextGold);
    title->setPositionY(264);
    panel->addChild(title);

    auto* tip = theme::EffectTip::create();
    tip->useSideMargin(336);
    overlay_->addChild(tip, 5);
    const auto addCard = [this, panel, tip](const content::CardSpec& spec, float x, bool upgraded) {
        const std::string caption = upgraded ? "锻造后" : "当前卡牌";
        auto* label = theme::createStyledLabel(caption + "  ·  " + std::to_string(spec.cost) + " 点能量",
                                               19, upgraded ? theme::kTextGreen : theme::kTextSecondary);
        label->setPosition(x, 210);
        panel->addChild(label);
        auto* card = deckCard(spec, run_->characterId(), 1.0f, tip);
        card->setPosition(x, 14);
        panel->addChild(card);
    };
    addCard(*original, -184, false);
    addCard(*upgrade, 184, true);
    auto* arrow = theme::createStyledLabel("→", 46, theme::kTextGold);
    arrow->setPositionY(14);
    panel->addChild(arrow);

    auto* hint = theme::createStyledLabel("只升级选中的这一张。确认后将离开营地。", 17,
                                          theme::kTextSecondary);
    hint->setPositionY(-195);
    panel->addChild(hint);
    auto* back = theme::createActionButton(
        "重选卡牌", Size(246, 52), theme::kPanelFillSoft, theme::kPanelBorder,
        theme::kTextPrimary, 20, [this, camp_id, scroll_percent]() {
            showDeck(DeckMode::Upgrade, camp_id, scroll_percent);
        });
    back->setPosition(-184, -252);
    panel->addChild(back);
    auto* confirm = theme::createActionButton(
        "确认锻造", Size(246, 52), theme::kBronzeFill, theme::kGoldBorder,
        theme::kTextGold, 20, [this, camp_id, deck_index, name = upgrade->name]() {
            finishChoice(run_->upgradeCardAtCamp(camp_id, deck_index),
                         "锻造完成，已升级为「" + name + "」。");
        });
    confirm->setPosition(184, -252);
    panel->addChild(confirm);
}

}  // namespace ui
