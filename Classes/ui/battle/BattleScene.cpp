#include "ui/battle/BattleScene.h"

#include "ui/MainMenuScene.h"
#include "ui/UiTheme.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>

namespace ui {

namespace {

template <class... Ts>
struct Overloaded : Ts... {
    using Ts::operator()...;
};
template <class... Ts>
Overloaded(Ts...) -> Overloaded<Ts...>;

std::string friendlyActionName(const std::string& action_id) {
    if (action_id == "bite") return "撕咬";
    if (action_id == "brace") return "架盾";
    if (action_id == "smash") return "重击";
    if (action_id == "strike") return "猛击";
    if (action_id == "slash") return "斩击";
    if (action_id == "guard") return "坚守";
    if (action_id == "enraged") return "狂暴重击";
    if (action_id == "toxic_mist") return "毒雾";
    return action_id;
}

std::string phaseText(battle::BattlePhase phase) {
    switch (phase) {
        case battle::BattlePhase::NotStarted:
            return "未开始";
        case battle::BattlePhase::PlayerTurn:
            return "你的回合";
        case battle::BattlePhase::EnemyTurn:
            return "敌方回合";
        case battle::BattlePhase::Finished:
            return "战斗结束";
    }
    return "";
}

void drawTargetReticle(cocos2d::DrawNode* draw, float hw, float hh, const cocos2d::Color4F& col) {
    constexpr float kArm = 20.0f;
    // Four Slay-the-Spire style corner targeting brackets
    draw->drawSegment(cocos2d::Vec2(-hw, hh), cocos2d::Vec2(-hw + kArm, hh), 2.5f, col);
    draw->drawSegment(cocos2d::Vec2(-hw, hh), cocos2d::Vec2(-hw, hh - kArm), 2.5f, col);

    draw->drawSegment(cocos2d::Vec2(hw, hh), cocos2d::Vec2(hw - kArm, hh), 2.5f, col);
    draw->drawSegment(cocos2d::Vec2(hw, hh), cocos2d::Vec2(hw, hh - kArm), 2.5f, col);

    draw->drawSegment(cocos2d::Vec2(-hw, -hh), cocos2d::Vec2(-hw + kArm, -hh), 2.5f, col);
    draw->drawSegment(cocos2d::Vec2(-hw, -hh), cocos2d::Vec2(-hw, -hh + kArm), 2.5f, col);

    draw->drawSegment(cocos2d::Vec2(hw, -hh), cocos2d::Vec2(hw - kArm, -hh), 2.5f, col);
    draw->drawSegment(cocos2d::Vec2(hw, -hh), cocos2d::Vec2(hw, -hh + kArm), 2.5f, col);
}

}  // namespace

cocos2d::Scene* BattleScene::createScene(std::shared_ptr<IBattleSession> session,
                                         FinishedCallback on_finished) {
    auto* scene = new (std::nothrow) BattleScene();
    if (scene != nullptr && scene->initWithSession(std::move(session), std::move(on_finished))) {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool BattleScene::initWithSession(std::shared_ptr<IBattleSession> session,
                                  FinishedCallback on_finished) {
    if (!cocos2d::Scene::init() || !session) {
        return false;
    }

    session_ = std::move(session);
    on_finished_ = std::move(on_finished);

    session_->setUpdateListener(
        [this](const battle::BattleState&, const std::vector<battle::BattleEvent>& events) {
            selected_card_id_ = std::nullopt;
            refreshAll();
            playEventEffects(events);
        });
    session_->setFeedbackListener([this](const battle::ValidationResult& status) {
        if (status.error != battle::BattleError::None) {
            showFeedback("操作无效：" + status.message, true);
        }
    });

    buildStaticLayout();
    refreshAll();
    scheduleUpdate();
    return true;
}

void BattleScene::update(float dt) {
    cocos2d::Scene::update(dt);
    if (session_) {
        session_->poll(dt);
    }
}

void BattleScene::onExit() {
    if (session_) {
        session_->setUpdateListener(nullptr);
        session_->setFeedbackListener(nullptr);
    }
    cocos2d::Scene::onExit();
}

void BattleScene::buildStaticLayout() {
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();

    addChild(cocos2d::LayerColor::create(theme::kBgDark), -4);
    if (auto* bg = theme::createFullScreenBg("art/bg_battle.png", visible_size, origin)) {
        addChild(bg, -3);
    }

    // Subtle dark vignette at bottom so fanned cards & energy orb pop cleanly over dungeon floor
    auto* bottom_grad = cocos2d::LayerGradient::create(
        cocos2d::Color4B(6, 8, 12, 215), cocos2d::Color4B(6, 8, 12, 0),
        cocos2d::Vec2(0.0f, 1.0f));
    bottom_grad->setContentSize(cocos2d::Size(visible_size.width, 235.0f));
    bottom_grad->setPosition(origin);
    addChild(bottom_grad, -2);

    // Compact semi-transparent combat log drawer on the right
    log_panel_root_ = cocos2d::Node::create();
    auto* log_panel = theme::createBoxNode(
        cocos2d::Size(304.0f, 384.0f), cocos2d::Color4F(0.06f, 0.08f, 0.12f, 0.80f),
        cocos2d::Color4F(0.42f, 0.38f, 0.32f, 0.9f));
    log_panel->setPosition(cocos2d::Vec2(origin.x + 1116.0f, origin.y + 462.0f));
    log_panel_root_->addChild(log_panel, 0);

    auto* log_title = theme::createStyledLabel("战斗日志（按结算顺序）", 15.5f, theme::kTextGold, true);
    log_title->setPosition(cocos2d::Vec2(origin.x + 1116.0f, origin.y + 636.0f));
    log_panel_root_->addChild(log_title, 1);

    log_scroll_ = cocos2d::ui::ScrollView::create();
    log_scroll_->setDirection(cocos2d::ui::ScrollView::Direction::VERTICAL);
    log_scroll_->setContentSize(cocos2d::Size(288.0f, 336.0f));
    log_scroll_->setAnchorPoint(cocos2d::Vec2(0.5f, 0.5f));
    log_scroll_->setPosition(cocos2d::Vec2(origin.x + 1116.0f, origin.y + 448.0f));
    log_scroll_->setBounceEnabled(true);
    log_panel_root_->addChild(log_scroll_, 2);
    addChild(log_panel_root_, 5);

    feedback_label_ = theme::createStyledLabel(
        "点击手牌打出；单体攻击牌先选中，再点击敌方目标（或再次点击该牌）打出",
        16.0f, theme::kTextGold, true);
    feedback_label_->setPosition(
        cocos2d::Vec2(origin.x + 560.0f, origin.y + 244.0f));
    addChild(feedback_label_, 8);

    hud_layer_ = cocos2d::Node::create();
    players_layer_ = cocos2d::Node::create();
    enemies_layer_ = cocos2d::Node::create();
    hand_layer_ = cocos2d::Node::create();
    fx_layer_ = cocos2d::Node::create();
    pile_overlay_layer_ = cocos2d::Node::create();
    overlay_layer_ = cocos2d::Node::create();

    addChild(players_layer_, 3);
    addChild(enemies_layer_, 3);
    addChild(hand_layer_, 6);
    addChild(hud_layer_, 7);
    addChild(fx_layer_, 12);
    addChild(pile_overlay_layer_, 22);
    addChild(overlay_layer_, 25);
}

void BattleScene::refreshAll() {
    if (!session_) {
        return;
    }

    unit_positions_.clear();
    unit_sprites_.clear();

    const auto& state = session_->getState();
    bool current_enemy_valid = false;
    if (selected_enemy_id_.has_value()) {
        for (const auto& enemy : state.enemies) {
            if (enemy.unit.id == *selected_enemy_id_ && enemy.unit.hp > 0) {
                current_enemy_valid = true;
                break;
            }
        }
    }
    if (!current_enemy_valid) {
        selected_enemy_id_ = std::nullopt;
        for (const auto& enemy : state.enemies) {
            if (enemy.unit.hp > 0) {
                selected_enemy_id_ = enemy.unit.id;
                break;
            }
        }
    }

    if (log_panel_root_ != nullptr) {
        log_panel_root_->setVisible(log_visible_);
    }

    rebuildTopHud();
    rebuildPlayers();
    rebuildEnemies();
    rebuildHandAndControls();
    rebuildBattleLog();
    rebuildPileOverlay();
    rebuildFinishOverlay();
}

void BattleScene::rebuildTopHud() {
    hud_layer_->removeAllChildren();
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& state = session_->getState();
    const float hud_y = origin.y + visible_size.height - 28.0f;

    auto* bg = theme::createBoxNode(
        cocos2d::Size(visible_size.width, 56.0f), cocos2d::Color4F(0.09f, 0.10f, 0.13f, 0.94f),
        cocos2d::Color4F(0.38f, 0.34f, 0.28f, 1.0f));
    bg->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, hud_y));
    hud_layer_->addChild(bg);

    const std::string mode_tag = session_->isMultiplayer() ? "联机" : "单机";
    auto* round_lbl = theme::createStyledLabel(
        "[" + mode_tag + "]  第 " + std::to_string(state.round) + " 回合 · " +
            phaseText(state.phase),
        18.5f, theme::kTextGold, true);
    round_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    round_lbl->setPosition(cocos2d::Vec2(origin.x + 20.0f, hud_y));
    hud_layer_->addChild(round_lbl);

    // Local player's real Relic sprites lined up in the top bar (authentic StS!)
    const battle::PlayerState* local_player = nullptr;
    for (const auto& player : state.players) {
        if (player.unit.id == session_->getLocalPlayerId()) {
            local_player = &player;
            break;
        }
    }

    if (local_player != nullptr) {
        if (auto* heart = theme::createFittedSprite("art/icon_heart.png", cocos2d::Size(26.0f, 26.0f))) {
            heart->setPosition(cocos2d::Vec2(origin.x + 300.0f, hud_y));
            hud_layer_->addChild(heart);
        }
        auto* hp_lbl = theme::createStyledLabel(
            std::to_string(local_player->unit.hp) + "/" +
                std::to_string(local_player->unit.maxHp),
            18.5f, theme::kTextRed, true);
        hp_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
        hp_lbl->setPosition(cocos2d::Vec2(origin.x + 318.0f, hud_y));
        hud_layer_->addChild(hp_lbl);

        float rx = origin.x + 432.0f;
        for (const auto& relic_id : local_player->relics) {
            auto* rnode = cocos2d::Node::create();
            rnode->setPosition(cocos2d::Vec2(rx, hud_y));
            if (auto* ico = theme::createFittedSprite(
                    theme::relicSpritePath(relic_id), cocos2d::Size(40.0f, 40.0f))) {
                rnode->addChild(ico);
            }
            const auto info = session_->findRelicInfo(relic_id);
            const std::string rname = info.has_value() ? info->name : relic_id;
            const std::string rdesc =
                info.has_value() ? (info->name + "：" + info->description) : relic_id;

            auto* rlbl = theme::createStyledLabel(rname, 14.0f, theme::kTextBlue, true);
            rlbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            rlbl->setPosition(cocos2d::Vec2(24.0f, 0.0f));
            rnode->addChild(rlbl);

            theme::attachCenteredClickHandler(
                rnode, cocos2d::Size(116.0f, 40.0f),
                [this, rdesc]() { showFeedback("遗物效果 — " + rdesc, false); });
            hud_layer_->addChild(rnode);
            rx += 136.0f;
        }
    }

    auto* log_btn = theme::createActionButton(
        log_visible_ ? "隐藏日志" : "显示日志", cocos2d::Size(98.0f, 34.0f),
        theme::kPanelFillSoft, theme::kPanelBorder, theme::kTextGold, 14.0f, [this]() {
            log_visible_ = !log_visible_;
            refreshAll();
        });
    log_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 196.0f, hud_y));
    hud_layer_->addChild(log_btn);

    auto* quit_btn = theme::createActionButton(
        "主菜单", cocos2d::Size(94.0f, 34.0f), theme::kPanelFillSoft, theme::kPanelBorder,
        theme::kTextSecondary, 14.0f, []() {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    quit_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 84.0f, hud_y));
    hud_layer_->addChild(quit_btn);
}

void BattleScene::rebuildPlayers() {
    players_layer_->removeAllChildren();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& players = session_->getState().players;
    const bool two_players = (players.size() >= 2);

    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& player = players[i];
        const bool is_local = (player.unit.id == session_->getLocalPlayerId());
        const bool dead = (player.unit.hp <= 0);

        const float x = two_players ? (origin.x + 150.0f + static_cast<float>(i) * 165.0f)
                                    : (origin.x + 258.0f);
        const float y = two_players ? (origin.y + 448.0f - static_cast<float>(i) * 34.0f)
                                    : (origin.y + 436.0f);
        const float sprite_dim = two_players ? 190.0f : 238.0f;

        auto* unit_node = cocos2d::Node::create();
        unit_node->setPosition(cocos2d::Vec2(x, y));

        // Ground shadow directly beneath hero's feet
        auto* shadow = cocos2d::DrawNode::create();
        shadow->drawSolidCircle(cocos2d::Vec2(0.0f, -sprite_dim * 0.46f), sprite_dim * 0.36f,
                                0.0f, 28, 1.35f, 0.25f,
                                cocos2d::Color4F(0.0f, 0.0f, 0.0f, 0.58f));
        unit_node->addChild(shadow, 0);

        // Actual Slay-the-Spire style Hero sprite!
        if (auto* sprite = theme::createFittedSprite(
                theme::heroSpritePath(player.characterId),
                cocos2d::Size(sprite_dim, sprite_dim))) {
            if (dead) {
                sprite->setColor(cocos2d::Color3B(110, 90, 95));
                sprite->setRotation(-18.0f);
            } else {
                const float base = sprite->getScale();
                sprite->runAction(cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                    cocos2d::ScaleTo::create(1.35f, base * 1.015f, base * 1.03f),
                    cocos2d::ScaleTo::create(1.35f, base, base), nullptr)));
            }
            unit_node->addChild(sprite, 1);
            unit_sprites_[player.unit.id] = sprite;
        }
        unit_positions_[player.unit.id] = cocos2d::Vec2(x, y);

        // Nameplate above hero in co-op (or subtle nameplate)
        std::string label_str = resolveUnitName(player.unit.id);
        if (two_players) {
            label_str += is_local ? " [你]" : " [队友]";
        }
        if (player.turnEnded && !dead) {
            label_str += " (已结束)";
        }
        auto* name_lbl = theme::createStyledLabel(
            label_str, 16.0f, is_local ? theme::kTextGold : theme::kTextPrimary, true);
        name_lbl->setPosition(cocos2d::Vec2(0.0f, sprite_dim * 0.52f + 12.0f));
        unit_node->addChild(name_lbl, 3);

        // Authentic StS HP Bar right below feet (with blue shield badge if block > 0!)
        auto* hp_bar = theme::createHpBar(
            cocos2d::Size(166.0f, 22.0f), player.unit.hp, player.unit.maxHp,
            cocos2d::Color4F(0.78f, 0.18f, 0.20f, 0.96f), player.unit.block);
        hp_bar->setPosition(cocos2d::Vec2(0.0f, -sprite_dim * 0.48f - 18.0f));
        unit_node->addChild(hp_bar, 3);

        // Status badges beneath HP bar (Block retain % and Poison icon)
        float status_x = -62.0f;
        const float status_y = -sprite_dim * 0.48f - 44.0f;
        if (player.unit.blockRetainPercent > 0) {
            auto* retain_lbl = theme::createStyledLabel(
                "格挡保留 " + std::to_string(player.unit.blockRetainPercent) + "%",
                13.5f, theme::kTextBlue, true);
            retain_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            retain_lbl->setPosition(cocos2d::Vec2(status_x, status_y));
            unit_node->addChild(retain_lbl, 3);
            status_x += 108.0f;
        }
        if (player.unit.poison > 0) {
            if (auto* p_ico = theme::createFittedSprite("art/icon_poison.png", cocos2d::Size(24.0f, 24.0f))) {
                p_ico->setPosition(cocos2d::Vec2(status_x + 12.0f, status_y));
                unit_node->addChild(p_ico, 3);
            }
            auto* p_lbl = theme::createStyledLabel(
                std::to_string(player.unit.poison), 15.0f, theme::kTextGreen, true);
            p_lbl->setPosition(cocos2d::Vec2(status_x + 32.0f, status_y));
            unit_node->addChild(p_lbl, 3);
        }

        players_layer_->addChild(unit_node);
    }
}

void BattleScene::rebuildEnemies() {
    enemies_layer_->removeAllChildren();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& enemies = session_->getState().enemies;
    if (enemies.empty()) {
        return;
    }

    const float center_x = log_visible_ ? (origin.x + 716.0f) : (origin.x + 860.0f);
    const float center_y = origin.y + 440.0f;
    const std::size_t count = enemies.size();
    const float spacing = count == 1 ? 0.0f : 230.0f;
    const float start_x =
        center_x - spacing * 0.5f * static_cast<float>(count > 1 ? count - 1 : 0);

    for (std::size_t i = 0; i < count; ++i) {
        const auto& enemy = enemies[i];
        const bool dead = (enemy.unit.hp <= 0);
        const bool targeted =
            selected_enemy_id_.has_value() && (*selected_enemy_id_ == enemy.unit.id);
        const bool is_boss = (enemy.definitionId == "guardian");
        const float sprite_dim = is_boss ? 270.0f : (count == 1 ? 236.0f : 196.0f);

        const float x = start_x + spacing * static_cast<float>(i);
        const float y = center_y;

        auto* unit_node = cocos2d::Node::create();
        unit_node->setPosition(cocos2d::Vec2(x, y));

        // Ground shadow beneath monster
        auto* shadow = cocos2d::DrawNode::create();
        shadow->drawSolidCircle(cocos2d::Vec2(0.0f, -sprite_dim * 0.45f), sprite_dim * 0.38f,
                                0.0f, 28, 1.35f, 0.25f,
                                cocos2d::Color4F(0.0f, 0.0f, 0.0f, 0.58f));
        unit_node->addChild(shadow, 0);

        // Golden Slay-the-Spire corner targeting reticle when targeted!
        if (targeted && !dead) {
            auto* reticle = cocos2d::DrawNode::create();
            drawTargetReticle(reticle, sprite_dim * 0.52f, sprite_dim * 0.50f, theme::kGoldBorder);
            unit_node->addChild(reticle, 4);
        }

        // Actual transparent monster sprite!
        if (auto* sprite = theme::createFittedSprite(
                theme::enemySpritePath(enemy.definitionId),
                cocos2d::Size(sprite_dim, sprite_dim))) {
            if (dead) {
                sprite->setColor(cocos2d::Color3B(90, 80, 86));
                sprite->setOpacity(115);
            } else {
                const float base = sprite->getScale();
                sprite->runAction(cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                    cocos2d::ScaleTo::create(1.15f, base * 1.02f, base * 1.035f),
                    cocos2d::ScaleTo::create(1.15f, base, base), nullptr)));
            }
            unit_node->addChild(sprite, 1);
            unit_sprites_[enemy.unit.id] = sprite;
        }
        unit_positions_[enemy.unit.id] = cocos2d::Vec2(x, y);

        // Floating authentic Slay-the-Spire Intent icon + big number directly ABOVE enemy head!
        if (!dead && enemy.intent.has_value()) {
            const auto& intent = *enemy.intent;
            auto* intent_node = cocos2d::Node::create();
            intent_node->setPosition(cocos2d::Vec2(0.0f, sprite_dim * 0.52f + 26.0f));

            if (auto* ico = theme::createFittedSprite(
                    theme::intentIconPath(intent.type), cocos2d::Size(48.0f, 48.0f))) {
                ico->setPosition(cocos2d::Vec2(-26.0f, 0.0f));
                intent_node->addChild(ico);
            }

            cocos2d::Color3B num_col = theme::kTextPrimary;
            if (intent.type == battle::EnemyIntentType::Attack) {
                num_col = theme::kTextRed;
            } else if (intent.type == battle::EnemyIntentType::Defend) {
                num_col = theme::kTextBlue;
            } else if (intent.type == battle::EnemyIntentType::ApplyPoison) {
                num_col = theme::kTextGreen;
            }

            const std::string val_text =
                intent.amount.has_value() ? std::to_string(*intent.amount) : "";
            auto* val_lbl = theme::createStyledLabel(val_text, 26.0f, num_col, true);
            val_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
            val_lbl->setPosition(cocos2d::Vec2(2.0f, 4.0f));
            intent_node->addChild(val_lbl, 2);

            auto* move_lbl = theme::createStyledLabel(
                friendlyActionName(intent.actionId), 13.5f, theme::kTextGold, true);
            move_lbl->setPosition(cocos2d::Vec2(4.0f, -18.0f));
            intent_node->addChild(move_lbl, 2);

            // Gentle floating bob animation
            intent_node->runAction(cocos2d::RepeatForever::create(cocos2d::Sequence::create(
                cocos2d::MoveBy::create(0.85f, cocos2d::Vec2(0.0f, 5.0f)),
                cocos2d::MoveBy::create(0.85f, cocos2d::Vec2(0.0f, -5.0f)), nullptr)));
            unit_node->addChild(intent_node, 5);
        }

        // HP bar right underneath monster's feet
        auto* hp_bar = theme::createHpBar(
            cocos2d::Size(166.0f, 22.0f), enemy.unit.hp, enemy.unit.maxHp,
            cocos2d::Color4F(0.80f, 0.19f, 0.21f, 0.96f), enemy.unit.block);
        hp_bar->setPosition(cocos2d::Vec2(0.0f, -sprite_dim * 0.46f - 18.0f));
        unit_node->addChild(hp_bar, 3);

        // Name + Poison stacks beneath HP bar
        auto* name_lbl = theme::createStyledLabel(
            resolveUnitName(enemy.unit.id) + (dead ? " [阵亡]" : ""), 16.0f,
            dead ? theme::kTextSecondary : theme::kTextPrimary, true);
        name_lbl->setPosition(cocos2d::Vec2(0.0f, -sprite_dim * 0.46f - 44.0f));
        unit_node->addChild(name_lbl, 3);

        if (enemy.unit.poison > 0 && !dead) {
            auto* p_node = cocos2d::Node::create();
            p_node->setPosition(cocos2d::Vec2(76.0f, -sprite_dim * 0.46f - 44.0f));
            if (auto* p_ico = theme::createFittedSprite("art/icon_poison.png", cocos2d::Size(26.0f, 26.0f))) {
                p_node->addChild(p_ico);
            }
            auto* p_lbl = theme::createStyledLabel(
                std::to_string(enemy.unit.poison), 16.0f, theme::kTextGreen, true);
            p_lbl->setPosition(cocos2d::Vec2(20.0f, 0.0f));
            p_node->addChild(p_lbl);
            unit_node->addChild(p_node, 4);
        }

        const battle::EntityId enemy_id = enemy.unit.id;
        theme::attachCenteredClickHandler(
            unit_node, cocos2d::Size(sprite_dim + 20.0f, sprite_dim + 64.0f),
            [this, enemy_id]() { onEnemyClicked(enemy_id); });

        enemies_layer_->addChild(unit_node);
    }
}

void BattleScene::rebuildHandAndControls() {
    hand_layer_->removeAllChildren();
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& state = session_->getState();

    const battle::PlayerState* local_player = nullptr;
    for (const auto& p : state.players) {
        if (p.unit.id == session_->getLocalPlayerId()) {
            local_player = &p;
            break;
        }
    }
    if (local_player == nullptr) {
        return;
    }

    // Bottom-Left: Classic glowing circular Slay-the-Spire Energy Orb!
    auto* orb_root = cocos2d::Node::create();
    orb_root->setPosition(cocos2d::Vec2(origin.x + 86.0f, origin.y + 154.0f));
    if (auto* orb = theme::createFittedSprite(
            theme::energyOrbPath(local_player->characterId), cocos2d::Size(98.0f, 98.0f))) {
        orb_root->addChild(orb, 0);
    }
    auto* energy_lbl = theme::createStyledLabel(
        std::to_string(local_player->energy) + "/" + std::to_string(state.rules.energyPerTurn),
        26.0f, local_player->energy > 0 ? theme::kTextPrimary : theme::kTextRed, true);
    orb_root->addChild(energy_lbl, 2);
    hand_layer_->addChild(orb_root, 5);

    // Draw pile clickable button underneath energy orb
    const cocos2d::Size draw_btn_size(122.0f, 64.0f);
    auto* draw_node = cocos2d::Node::create();
    draw_node->setPosition(cocos2d::Vec2(origin.x + 86.0f, origin.y + 54.0f));
    draw_node->addChild(theme::createBoxNode(
        draw_btn_size, cocos2d::Color4F(0.09f, 0.14f, 0.22f, 0.88f), theme::kPanelBorder));
    if (auto* deck_ico = theme::createFittedSprite("art/icon_deck.png", cocos2d::Size(38.0f, 38.0f))) {
        deck_ico->setPosition(cocos2d::Vec2(-34.0f, 0.0f));
        draw_node->addChild(deck_ico);
    }
    auto* draw_lbl = theme::createStyledLabel(
        "抽牌\n" + std::to_string(local_player->drawPile.size()) + " 张", 15.0f, theme::kTextBlue,
        true);
    draw_lbl->setAlignment(cocos2d::TextHAlignment::CENTER, cocos2d::TextVAlignment::CENTER);
    draw_lbl->setPosition(cocos2d::Vec2(20.0f, 0.0f));
    draw_node->addChild(draw_lbl);
    theme::attachCenteredClickHandler(
        draw_node, draw_btn_size, [this]() { openPileModal(PileModal::DrawPile); });
    hand_layer_->addChild(draw_node, 5);

    // Bottom-Right: Classic bronze-gold End Turn button + clickable Discard/Exhaust pile buttons
    auto* end_turn_btn = theme::createActionButton(
        local_player->turnEnded ? "已结束" : "结束回合", cocos2d::Size(156.0f, 56.0f),
        local_player->turnEnded ? theme::kPanelFill : theme::kBronzeFill, theme::kGoldBorder,
        theme::kTextGold, 22.0f, [this]() { onEndTurnClicked(); });
    end_turn_btn->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width - 96.0f, origin.y + 158.0f));
    hand_layer_->addChild(end_turn_btn, 5);

    auto* discard_btn = theme::createActionButton(
        "弃牌堆 " + std::to_string(local_player->discardPile.size()), cocos2d::Size(156.0f, 38.0f),
        cocos2d::Color4F(0.14f, 0.13f, 0.19f, 0.90f), theme::kPanelBorder, theme::kTextPrimary,
        15.0f, [this]() { openPileModal(PileModal::DiscardPile); });
    discard_btn->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width - 96.0f, origin.y + 92.0f));
    hand_layer_->addChild(discard_btn, 5);

    auto* exhaust_btn = theme::createActionButton(
        "消耗堆 " + std::to_string(local_player->exhaustPile.size()), cocos2d::Size(156.0f, 34.0f),
        cocos2d::Color4F(0.18f, 0.11f, 0.14f, 0.88f), theme::kPanelBorder, theme::kTextSecondary,
        14.0f, [this]() { openPileModal(PileModal::ExhaustPile); });
    exhaust_btn->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width - 96.0f, origin.y + 46.0f));
    hand_layer_->addChild(exhaust_btn, 5);

    // Bottom-Center: Authentic Fanned Slay-the-Spire Hand of Real Spire Cards!
    const auto& hand = local_player->hand;
    if (hand.empty()) {
        auto* empty_lbl = theme::createStyledLabel(
            "手牌为空 — 请点击右侧「结束回合」", 20.0f, theme::kTextSecondary, true);
        empty_lbl->setPosition(cocos2d::Vec2(origin.x + 632.0f, origin.y + 114.0f));
        hand_layer_->addChild(empty_lbl, 4);
        return;
    }

    const std::size_t n = hand.size();
    const float base_scale = n <= 6 ? 0.65f : (n <= 8 ? 0.56f : 0.49f);
    const float card_spacing = n <= 5 ? 148.0f : std::max(84.0f, 820.0f / static_cast<float>(n));
    const float center_x = origin.x + 628.0f;
    const float mid_idx = 0.5f * static_cast<float>(n - 1);

    for (std::size_t i = 0; i < n; ++i) {
        const auto& inst = hand[i];
        const auto info = session_->findCardInfo(inst.definitionId);
        const bool selected = selected_card_id_.has_value() && (*selected_card_id_ == inst.id);
        const int cost = info.has_value() ? info->cost : 0;
        const bool affordable = (local_player->energy >= cost) && !local_player->turnEnded;

        theme::CardRenderSpec render;
        render.id = inst.definitionId;
        render.name = info.has_value() ? info->name : inst.definitionId;
        render.description = info.has_value() ? info->description : "";
        if (info.has_value() && !info->ownerCharacterId.empty()) {
            render.ownerCharacterId = info->ownerCharacterId;
        } else if (inst.definitionId == "strike" || inst.definitionId == "defend") {
            render.ownerCharacterId = local_player->characterId;
        } else {
            render.ownerCharacterId = "";
        }
        render.cost = cost;
        render.type = info.has_value() ? info->type : battle::CardType::Skill;
        render.isRare = info.has_value() && info->isRare;
        render.exhaust = info.has_value() && info->exhaust;
        render.affordable = affordable;
        render.selected = selected;

        const float offset = static_cast<float>(i) - mid_idx;
        const float fan_angle = selected ? 0.0f : offset * (n <= 5 ? 2.6f : 1.7f);
        const float arch_y = selected ? 44.0f : -(offset * offset) * 2.2f;
        const float scale = selected ? std::min(0.84f, base_scale + 0.17f) : base_scale;

        auto* card = theme::createSpireCardNode(render, scale);
        card->setPosition(cocos2d::Vec2(center_x + offset * card_spacing, origin.y + 114.0f + arch_y));
        card->setRotation(fan_angle);

        const battle::CardInstanceId inst_id = inst.id;
        theme::attachCenteredClickHandler(
            card, cocos2d::Size(236.0f, 336.0f), [this, inst_id]() { onCardClicked(inst_id); });

        hand_layer_->addChild(card, selected ? 30 : static_cast<int>(i) + 1);
    }
}

void BattleScene::rebuildBattleLog() {
    if (log_scroll_ == nullptr) {
        return;
    }
    log_scroll_->removeAllChildren();

    const auto& log = session_->getLog();
    const float view_w = log_scroll_->getContentSize().width;
    const float view_h = log_scroll_->getContentSize().height;

    const std::size_t start_idx = log.size() > 80 ? log.size() - 80 : 0;
    std::vector<cocos2d::Label*> labels;
    labels.reserve(log.size() - start_idx);

    float total_height = 10.0f;
    for (std::size_t i = start_idx; i < log.size(); ++i) {
        const std::string line = formatEventLine(log[i]);
        auto* lbl = cocos2d::Label::createWithSystemFont(line, theme::kFontName, 12.5f);
        lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 1.0f));
        lbl->setDimensions(view_w - 10.0f, 0.0f);
        lbl->setColor(std::holds_alternative<battle::RelicTriggered>(log[i].data)
                          ? theme::kTextGold
                          : (std::holds_alternative<battle::EnemyIntentChanged>(log[i].data)
                                 ? theme::kTextPurple
                                 : (std::holds_alternative<battle::BattleEnded>(log[i].data)
                                        ? theme::kTextGreen
                                        : theme::kTextPrimary)));
        total_height += lbl->getContentSize().height + 5.0f;
        labels.push_back(lbl);
    }

    const float inner_h = std::max(view_h, total_height);
    log_scroll_->setInnerContainerSize(cocos2d::Size(view_w, inner_h));

    float y = inner_h - 6.0f;
    for (auto* lbl : labels) {
        lbl->setPosition(cocos2d::Vec2(5.0f, y));
        log_scroll_->addChild(lbl);
        y -= (lbl->getContentSize().height + 5.0f);
    }

    log_scroll_->jumpToBottom();
}

void BattleScene::openPileModal(PileModal modal) {
    active_pile_modal_ = (active_pile_modal_ == modal) ? PileModal::None : modal;
    rebuildPileOverlay();
}

void BattleScene::rebuildPileOverlay() {
    if (pile_overlay_layer_ == nullptr) {
        return;
    }
    pile_overlay_layer_->removeAllChildren();
    if (active_pile_modal_ == PileModal::None || !session_) {
        return;
    }

    const battle::PlayerState* local_player = nullptr;
    for (const auto& p : session_->getState().players) {
        if (p.unit.id == session_->getLocalPlayerId()) {
            local_player = &p;
            break;
        }
    }
    if (local_player == nullptr) {
        return;
    }

    const std::vector<battle::CardInstance>* pile = nullptr;
    std::string title;
    std::string subtitle;
    switch (active_pile_modal_) {
        case PileModal::DrawPile:
            pile = &local_player->drawPile;
            title = "抽牌堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "抽牌堆为空时将自动洗混弃牌堆补入；以下展示本堆剩余卡牌";
            break;
        case PileModal::DiscardPile:
            pile = &local_player->discardPile;
            title = "弃牌堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "已打出与回合末弃置的卡牌会进入弃牌堆，待下次洗牌重抽";
            break;
        case PileModal::ExhaustPile:
            pile = &local_player->exhaustPile;
            title = "消耗堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "本场战斗中已消耗的卡牌（本场不会再洗回抽牌堆）";
            break;
        case PileModal::None:
            return;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    auto* dimmer = cocos2d::LayerColor::create(cocos2d::Color4B(6, 8, 12, 212));
    pile_overlay_layer_->addChild(dimmer, 0);

    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    dimmer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, dimmer);

    auto* heading = theme::createStyledLabel(title, 30.0f, theme::kTextGold, true);
    heading->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 50.0f));
    pile_overlay_layer_->addChild(heading, 2);

    auto* sub_lbl = theme::createStyledLabel(subtitle, 16.0f, theme::kTextSecondary, true);
    sub_lbl->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 86.0f));
    pile_overlay_layer_->addChild(sub_lbl, 2);

    if (pile->empty()) {
        auto* empty_lbl = theme::createStyledLabel("当前牌堆为空", 24.0f, theme::kTextSecondary, true);
        empty_lbl->setPosition(cocos2d::Vec2(cx, cy));
        pile_overlay_layer_->addChild(empty_lbl, 2);
    } else {
        auto* scroll = cocos2d::ui::ScrollView::create();
        scroll->setDirection(cocos2d::ui::ScrollView::Direction::VERTICAL);
        scroll->setContentSize(cocos2d::Size(1020.0f, 500.0f));
        scroll->setAnchorPoint(cocos2d::Vec2(0.5f, 0.5f));
        scroll->setPosition(cocos2d::Vec2(cx, cy - 12.0f));
        scroll->setBounceEnabled(true);

        constexpr int kCols = 5;
        constexpr float kCardScale = 0.72f;
        constexpr float kCellW = 196.0f;
        constexpr float kCellH = 264.0f;

        // Display in clean sorted order by definitionId for draw pile (like Slay the Spire),
        // or chronological order for discard/exhaust piles.
        std::vector<battle::CardInstance> display_cards = *pile;
        if (active_pile_modal_ == PileModal::DrawPile) {
            std::sort(display_cards.begin(), display_cards.end(),
                      [](const battle::CardInstance& a, const battle::CardInstance& b) {
                          return a.definitionId < b.definitionId;
                      });
        }

        const int rows = static_cast<int>((display_cards.size() + kCols - 1) / kCols);
        const float inner_h = std::max(500.0f, static_cast<float>(rows) * kCellH + 20.0f);
        scroll->setInnerContainerSize(cocos2d::Size(1020.0f, inner_h));

        for (std::size_t i = 0; i < display_cards.size(); ++i) {
            const auto& inst = display_cards[i];
            const auto info = session_->findCardInfo(inst.definitionId);
            theme::CardRenderSpec render;
            render.id = inst.definitionId;
            render.name = info.has_value() ? info->name : inst.definitionId;
            render.description = info.has_value() ? info->description : "";
            if (info.has_value() && !info->ownerCharacterId.empty()) {
                render.ownerCharacterId = info->ownerCharacterId;
            } else if (inst.definitionId == "strike" || inst.definitionId == "defend") {
                render.ownerCharacterId = local_player->characterId;
            } else {
                render.ownerCharacterId = "";
            }
            render.cost = info.has_value() ? info->cost : 0;
            render.type = info.has_value() ? info->type : battle::CardType::Skill;
            render.isRare = info.has_value() && info->isRare;
            render.exhaust = info.has_value() && info->exhaust;
            render.affordable = true;

            auto* card_node = theme::createSpireCardNode(render, kCardScale);
            const int col = static_cast<int>(i % kCols);
            const int row = static_cast<int>(i / kCols);
            const float x = 112.0f + static_cast<float>(col) * kCellW;
            const float y = inner_h - 144.0f - static_cast<float>(row) * kCellH;
            card_node->setPosition(cocos2d::Vec2(x, y));
            scroll->addChild(card_node);
        }
        pile_overlay_layer_->addChild(scroll, 2);
    }

    auto* close_btn = theme::createActionButton(
        "返回战斗", cocos2d::Size(196.0f, 46.0f), theme::kCrimsonFill, theme::kGoldBorder,
        theme::kTextPrimary, 19.0f, [this]() { openPileModal(PileModal::None); });
    close_btn->setPosition(cocos2d::Vec2(cx, origin.y + 44.0f));
    pile_overlay_layer_->addChild(close_btn, 3);
}

void BattleScene::rebuildFinishOverlay() {
    overlay_layer_->removeAllChildren();
    if (!session_->isFinished()) {
        return;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    auto* dimmer = cocos2d::LayerColor::create(cocos2d::Color4B(0, 0, 0, 160));
    overlay_layer_->addChild(dimmer);

    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    dimmer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, dimmer);

    const bool victory = (session_->getState().outcome == battle::BattleOutcome::Victory);
    const cocos2d::Size box_size(460.0f, 224.0f);
    auto* box = cocos2d::Node::create();
    box->setPosition(cocos2d::Vec2(cx, cy));
    box->addChild(theme::createBoxNode(
        box_size, theme::kPanelFill, victory ? theme::kGoldBorder : theme::kPanelBorder));
    overlay_layer_->addChild(box);

    auto* title = theme::createStyledLabel(
        victory ? "战 斗 胜 利 ！" : "战 斗 失 败", 38.0f,
        victory ? theme::kTextGold : theme::kTextRed, true);
    title->setPosition(cocos2d::Vec2(0.0f, 54.0f));
    box->addChild(title);

    auto* sub = theme::createStyledLabel(
        victory ? "点击继续领取战后奖励或进入结算" : "点击继续查看本次冒险结算",
        17.0f, theme::kTextSecondary, true);
    sub->setPosition(cocos2d::Vec2(0.0f, 6.0f));
    box->addChild(sub);

    auto* continue_btn = theme::createActionButton(
        "继 续 ▶", cocos2d::Size(204.0f, 50.0f),
        victory ? theme::kBronzeFill : theme::kCrimsonFill, theme::kGoldBorder,
        theme::kTextGold, 21.0f, [this]() {
            if (finish_callback_invoked_) {
                return;
            }
            finish_callback_invoked_ = true;
            if (on_finished_) {
                on_finished_(session_->getState());
            } else {
                cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
            }
        });
    continue_btn->setPosition(cocos2d::Vec2(0.0f, -58.0f));
    box->addChild(continue_btn);
}

void BattleScene::spawnFloatingText(const cocos2d::Vec2& pos,
                                    const std::string& text,
                                    const cocos2d::Color3B& color,
                                    float font_size,
                                    float delay) {
    if (fx_layer_ == nullptr) {
        return;
    }
    auto* lbl = theme::createStyledLabel(text, font_size, color, true);
    lbl->setPosition(pos);
    lbl->setOpacity(0);
    fx_layer_->addChild(lbl);

    auto* seq = cocos2d::Sequence::create(
        cocos2d::DelayTime::create(delay),
        cocos2d::FadeIn::create(0.06f),
        cocos2d::Spawn::create(
            cocos2d::MoveBy::create(0.95f, cocos2d::Vec2(0.0f, 64.0f)),
            cocos2d::Sequence::create(cocos2d::DelayTime::create(0.45f),
                                      cocos2d::FadeOut::create(0.50f), nullptr),
            nullptr),
        cocos2d::RemoveSelf::create(), nullptr);
    lbl->runAction(seq);
}

void BattleScene::playEventEffects(const std::vector<battle::BattleEvent>& events) {
    float stagger = 0.0f;
    for (const auto& ev : events) {
        std::visit(
            Overloaded{
                [this](const battle::CardPlayed& e) {
                    auto it = unit_sprites_.find(e.playerId);
                    if (it != unit_sprites_.end() && it->second != nullptr) {
                        it->second->runAction(cocos2d::Sequence::create(
                            cocos2d::MoveBy::create(0.09f, cocos2d::Vec2(38.0f, 6.0f)),
                            cocos2d::MoveBy::create(0.14f, cocos2d::Vec2(-38.0f, -6.0f)),
                            nullptr));
                    }
                },
                [this](const battle::EnemyAction& e) {
                    auto it = unit_sprites_.find(e.enemyId);
                    if (it != unit_sprites_.end() && it->second != nullptr) {
                        it->second->runAction(cocos2d::Sequence::create(
                            cocos2d::MoveBy::create(0.10f, cocos2d::Vec2(-36.0f, 4.0f)),
                            cocos2d::MoveBy::create(0.16f, cocos2d::Vec2(36.0f, -4.0f)),
                            nullptr));
                    }
                },
                [this, &stagger](const battle::DamageDealt& e) {
                    auto sit = unit_sprites_.find(e.targetId);
                    if (sit != unit_sprites_.end() && sit->second != nullptr) {
                        sit->second->runAction(cocos2d::Sequence::create(
                            cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(10.0f, 0.0f)),
                            cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(-20.0f, 0.0f)),
                            cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(10.0f, 0.0f)), nullptr));
                    }
                    auto pit = unit_positions_.find(e.targetId);
                    if (pit != unit_positions_.end()) {
                        if (e.hpLost > 0) {
                            spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 42.0f),
                                              "-" + std::to_string(e.hpLost), theme::kTextRed,
                                              30.0f, stagger);
                        } else if (e.blockAbsorbed > 0) {
                            spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 42.0f),
                                              "格挡 " + std::to_string(e.blockAbsorbed),
                                              theme::kTextBlue, 22.0f, stagger);
                        }
                        stagger += 0.10f;
                    }
                },
                [this, &stagger](const battle::BlockGained& e) {
                    auto pit = unit_positions_.find(e.targetId);
                    if (pit != unit_positions_.end()) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 24.0f),
                                          "+" + std::to_string(e.amount) + " 格挡",
                                          theme::kTextBlue, 22.0f, stagger);
                        stagger += 0.08f;
                    }
                },
                [this, &stagger](const battle::PoisonChanged& e) {
                    const int diff = e.currentStacks - e.previousStacks;
                    auto pit = unit_positions_.find(e.targetId);
                    if (diff > 0 && pit != unit_positions_.end()) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(22.0f, 34.0f),
                                          "+" + std::to_string(diff) + " 中毒", theme::kTextGreen,
                                          22.0f, stagger);
                        stagger += 0.08f;
                    }
                },
                [this, &stagger](const battle::HpLost& e) {
                    auto pit = unit_positions_.find(e.targetId);
                    if (pit != unit_positions_.end() && e.amount > 0) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(-16.0f, 48.0f),
                                          "-" + std::to_string(e.amount) + " 毒伤",
                                          theme::kTextGreen, 24.0f, stagger);
                        stagger += 0.08f;
                    }
                },
                [this, &stagger](const battle::HpHealed& e) {
                    auto pit = unit_positions_.find(e.targetId);
                    if (pit != unit_positions_.end() && e.amount > 0) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 40.0f),
                                          "+" + std::to_string(e.amount) + " HP", theme::kTextGreen,
                                          24.0f, stagger);
                        stagger += 0.08f;
                    }
                },
                [this, &stagger](const battle::RelicTriggered& e) {
                    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
                    spawnFloatingText(cocos2d::Vec2(origin.x + 560.0f, origin.y + 622.0f),
                                      "【遗物触发】" + resolveRelicName(e.relicId),
                                      theme::kTextGold, 20.0f, stagger);
                    stagger += 0.12f;
                },
                [this, &stagger](const battle::EnemyIntentChanged& e) {
                    if (e.intent.has_value() && e.intent->actionId == "enraged") {
                        auto pit = unit_positions_.find(e.enemyId);
                        if (pit != unit_positions_.end()) {
                            spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 125.0f),
                                              "狂暴！意图变更为 12 伤害", theme::kTextGold, 22.0f,
                                              stagger);
                            stagger += 0.10f;
                        }
                    }
                },
                [](const auto&) {}},
            ev.data);
    }
}

void BattleScene::onCardClicked(battle::CardInstanceId instance_id) {
    const auto& state = session_->getState();
    const battle::PlayerState* local_player = nullptr;
    for (const auto& p : state.players) {
        if (p.unit.id == session_->getLocalPlayerId()) {
            local_player = &p;
            break;
        }
    }
    if (local_player == nullptr) {
        return;
    }

    const battle::CardInstance* clicked = nullptr;
    for (const auto& inst : local_player->hand) {
        if (inst.id == instance_id) {
            clicked = &inst;
            break;
        }
    }
    if (clicked == nullptr) {
        return;
    }

    const auto info = session_->findCardInfo(clicked->definitionId);
    const bool needs_enemy =
        info.has_value() && info->targetType == battle::TargetType::SingleEnemy;

    if (!needs_enemy) {
        battle::BattleCommand cmd;
        cmd.playerId = session_->getLocalPlayerId();
        cmd.operation = battle::PlayCard{instance_id, std::nullopt};
        submitBattleCommand(cmd);
        return;
    }

    if (selected_card_id_.has_value() && *selected_card_id_ == instance_id) {
        battle::BattleCommand cmd;
        cmd.playerId = session_->getLocalPlayerId();
        cmd.operation = battle::PlayCard{instance_id, selected_enemy_id_};
        submitBattleCommand(cmd);
        return;
    }

    selected_card_id_ = instance_id;
    showFeedback("已选中《" + (info.has_value() ? info->name : clicked->definitionId) +
                     "》：点击敌人打出，或再次点击该牌攻击当前框选目标。",
                 false);
    rebuildHandAndControls();
}

void BattleScene::onEnemyClicked(battle::EntityId enemy_id) {
    if (selected_card_id_.has_value()) {
        battle::BattleCommand cmd;
        cmd.playerId = session_->getLocalPlayerId();
        cmd.operation = battle::PlayCard{*selected_card_id_, enemy_id};
        submitBattleCommand(cmd);
        return;
    }

    selected_enemy_id_ = enemy_id;
    showFeedback("已锁定目标：" + resolveUnitName(enemy_id), false);
    rebuildEnemies();
}

void BattleScene::onEndTurnClicked() {
    selected_card_id_ = std::nullopt;
    battle::BattleCommand cmd;
    cmd.playerId = session_->getLocalPlayerId();
    cmd.operation = battle::EndTurn{};
    submitBattleCommand(cmd);
}

void BattleScene::submitBattleCommand(const battle::BattleCommand& command) {
    const auto result = session_->submitCommand(command);
    if (result.error == battle::BattleError::None) {
        showFeedback("操作已结算。", false);
    }
}

void BattleScene::showFeedback(const std::string& message, bool is_error) {
    if (feedback_label_ != nullptr) {
        feedback_label_->setString(message);
        feedback_label_->setColor(is_error ? theme::kTextRed : theme::kTextGold);
        if (is_error) {
            feedback_label_->stopAllActions();
            feedback_label_->runAction(cocos2d::Sequence::create(
                cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(8.0f, 0.0f)),
                cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(-16.0f, 0.0f)),
                cocos2d::MoveBy::create(0.04f, cocos2d::Vec2(8.0f, 0.0f)), nullptr));
        }
    }
}

std::string BattleScene::resolveUnitName(battle::EntityId id) const {
    const auto& state = session_->getState();
    for (const auto& player : state.players) {
        if (player.unit.id == id) {
            const auto info = session_->findCharacterInfo(player.characterId);
            return info.has_value() ? info->name : player.characterId;
        }
    }
    for (const auto& enemy : state.enemies) {
        if (enemy.unit.id == id) {
            const auto info = session_->findEnemyInfo(enemy.definitionId);
            return info.has_value() ? info->name : enemy.definitionId;
        }
    }
    return "单位#" + std::to_string(id);
}

std::string BattleScene::resolveCardName(const battle::CardId& id) const {
    const auto info = session_->findCardInfo(id);
    return info.has_value() ? info->name : id;
}

std::string BattleScene::resolveRelicName(const battle::RelicId& id) const {
    const auto info = session_->findRelicInfo(id);
    return info.has_value() ? info->name : id;
}

std::string BattleScene::formatIntentText(const battle::EnemyIntent& intent) const {
    const std::string move_name = friendlyActionName(intent.actionId);
    const std::string amount_str =
        intent.amount.has_value() ? std::to_string(*intent.amount) : "";
    switch (intent.type) {
        case battle::EnemyIntentType::Attack:
            return "攻击 " + amount_str + "（" + move_name + "）";
        case battle::EnemyIntentType::Defend:
            return "格挡 " + amount_str + "（" + move_name + "）";
        case battle::EnemyIntentType::ApplyPoison:
            return "施毒 " + amount_str + "（" + move_name + "）";
        case battle::EnemyIntentType::Other:
            return move_name + (amount_str.empty() ? "" : " " + amount_str);
    }
    return move_name;
}

std::string BattleScene::formatEventLine(const battle::BattleEvent& event) const {
    const std::string prefix = "#" + std::to_string(event.sequence) + " ";
    return prefix + std::visit(
                        Overloaded{
                            [](const battle::BattleStarted&) -> std::string {
                                return "=== 战斗开始 ===";
                            },
                            [this](const battle::TurnStarted& e) -> std::string {
                                return "[回合开始] " + resolveUnitName(e.unitId);
                            },
                            [this](const battle::TurnEnded& e) -> std::string {
                                return "[回合结束] " + resolveUnitName(e.unitId);
                            },
                            [this](const battle::CardDrawn& e) -> std::string {
                                return resolveUnitName(e.playerId) + " 抽到《" +
                                       resolveCardName(e.card.definitionId) + "》";
                            },
                            [this](const battle::CardPlayed& e) -> std::string {
                                std::string s = resolveUnitName(e.playerId) + " 打出《" +
                                                resolveCardName(e.card.definitionId) + "》";
                                if (e.targetId.has_value() && *e.targetId != e.playerId) {
                                    s += " -> " + resolveUnitName(*e.targetId);
                                }
                                return s;
                            },
                            [this](const battle::CardDiscarded& e) -> std::string {
                                return resolveUnitName(e.playerId) + " 弃置《" +
                                       resolveCardName(e.card.definitionId) + "》";
                            },
                            [this](const battle::CardExhausted& e) -> std::string {
                                return resolveUnitName(e.playerId) + " 消耗《" +
                                       resolveCardName(e.card.definitionId) + "》";
                            },
                            [this](const battle::DeckShuffled& e) -> std::string {
                                return "[洗牌] " + resolveUnitName(e.playerId) + " 洗混抽牌堆（" +
                                       std::to_string(e.cardCount) + " 张）";
                            },
                            [this](const battle::EnergyChanged& e) -> std::string {
                                return resolveUnitName(e.playerId) + " 能量 " +
                                       std::to_string(e.previousEnergy) + " -> " +
                                       std::to_string(e.currentEnergy);
                            },
                            [this](const battle::DamageDealt& e) -> std::string {
                                return resolveUnitName(e.targetId) + " 受到 " +
                                       std::to_string(e.incomingDamage) + " 伤害（格挡 " +
                                       std::to_string(e.blockAbsorbed) + "，扣血 " +
                                       std::to_string(e.hpLost) + "）";
                            },
                            [this](const battle::BlockGained& e) -> std::string {
                                return resolveUnitName(e.targetId) + " 获得 " +
                                       std::to_string(e.amount) + " 格挡";
                            },
                            [this](const battle::BlockLost& e) -> std::string {
                                return resolveUnitName(e.targetId) + " 格挡衰减 -" +
                                       std::to_string(e.amount);
                            },
                            [this](const battle::HpLost& e) -> std::string {
                                return resolveUnitName(e.targetId) +
                                       (e.cause == battle::HpLossCause::Poison
                                            ? " 中毒无视格挡扣血 "
                                            : " 直接失去生命 ") +
                                       std::to_string(e.amount);
                            },
                            [this](const battle::HpHealed& e) -> std::string {
                                return resolveUnitName(e.targetId) + " 回复 " +
                                       std::to_string(e.amount) + " 生命";
                            },
                            [this](const battle::PoisonChanged& e) -> std::string {
                                return resolveUnitName(e.targetId) + " 中毒 " +
                                       std::to_string(e.previousStacks) + " -> " +
                                       std::to_string(e.currentStacks) + " 层";
                            },
                            [this](const battle::RelicTriggered& e) -> std::string {
                                return "[遗物触发] " + resolveUnitName(e.ownerId) + " 的【" +
                                       resolveRelicName(e.relicId) + "】";
                            },
                            [this](const battle::EnemyIntentChanged& e) -> std::string {
                                if (!e.intent.has_value()) {
                                    return "[意图清除] " + resolveUnitName(e.enemyId);
                                }
                                return "[意图更新] " + resolveUnitName(e.enemyId) + " -> " +
                                       formatIntentText(*e.intent);
                            },
                            [this](const battle::EnemyAction& e) -> std::string {
                                return "[敌方行动] " + resolveUnitName(e.enemyId) + " 执行 " +
                                       formatIntentText(e.intent);
                            },
                            [this](const battle::UnitDied& e) -> std::string {
                                return "[阵亡] " + resolveUnitName(e.unitId) + " 倒下！";
                            },
                            [](const battle::BattleEnded& e) -> std::string {
                                return e.outcome == battle::BattleOutcome::Victory
                                           ? "=== 战斗胜利 ==="
                                           : "=== 战斗失败 ===";
                            }},
                        event.data);
}

}  // namespace ui
