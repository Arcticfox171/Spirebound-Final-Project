#include "ui/battle/BattleScene.h"

#include "ui/MainMenuScene.h"
#include "ui/battle/LanBattleSession.h"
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

std::string statusTypeName(battle::StatusType type) {
    switch (type) {
        case battle::StatusType::Strength:
            return "力量";
        case battle::StatusType::Dexterity:
            return "敏捷";
        case battle::StatusType::Vulnerable:
            return "易伤";
        case battle::StatusType::Weak:
            return "虚弱";
        case battle::StatusType::Metallicize:
            return "金属化";
        case battle::StatusType::Barricade:
            return "壁垒";
        case battle::StatusType::NoxiousFumes:
            return "毒雾";
    }
    return "状态";
}

bool isStarterBasicCard(const battle::CardId& id) {
    return id == "strike" || id == "strike+" || id == "defend" || id == "defend+";
}

bool hasAttackCounterRelic(const std::vector<battle::RelicId>& relics) {
    for (const auto& id : relics) {
        if (id == "kunai" || id == "shuriken" || id == "ornamental_fan") {
            return true;
        }
    }
    return false;
}

struct StatusBadgeSpec {
    std::string text;
    cocos2d::Color4F fill;
    cocos2d::Color4F border;
    cocos2d::Color3B text_color;
};

cocos2d::Node* createStatusBadgesRow(theme::EffectTip* tip, const battle::UnitState& unit,
                                     int attacks_played_this_turn,
                                     bool show_attack_counter,
                                     float max_row_width) {
    std::vector<StatusBadgeSpec> badges;
    if (unit.strength > 0) {
        badges.push_back({"力量 +" + std::to_string(unit.strength),
                          cocos2d::Color4F(0.46f, 0.14f, 0.14f, 0.92f),
                          cocos2d::Color4F(0.95f, 0.42f, 0.36f, 0.95f), theme::kTextRed});
    }
    if (unit.dexterity > 0) {
        badges.push_back({"敏捷 +" + std::to_string(unit.dexterity),
                          cocos2d::Color4F(0.10f, 0.34f, 0.28f, 0.92f),
                          cocos2d::Color4F(0.42f, 0.90f, 0.68f, 0.95f), theme::kTextGreen});
    }
    if (unit.vulnerable > 0) {
        badges.push_back({"易伤 " + std::to_string(unit.vulnerable),
                          cocos2d::Color4F(0.50f, 0.22f, 0.08f, 0.92f),
                          cocos2d::Color4F(1.00f, 0.64f, 0.30f, 0.95f),
                          cocos2d::Color3B(255, 198, 128)});
    }
    if (unit.weak > 0) {
        badges.push_back({"虚弱 " + std::to_string(unit.weak),
                          cocos2d::Color4F(0.28f, 0.14f, 0.42f, 0.92f),
                          cocos2d::Color4F(0.78f, 0.56f, 0.98f, 0.95f), theme::kTextPurple});
    }
    if (unit.metallicize > 0) {
        badges.push_back({"金属化 " + std::to_string(unit.metallicize),
                          cocos2d::Color4F(0.14f, 0.26f, 0.44f, 0.92f),
                          cocos2d::Color4F(0.54f, 0.80f, 1.00f, 0.95f), theme::kTextBlue});
    }
    if (unit.barricade) {
        badges.push_back({"壁垒",
                          cocos2d::Color4F(0.44f, 0.32f, 0.10f, 0.92f),
                          theme::kGoldBorder, theme::kTextGold});
    } else if (unit.blockRetainPercent > 0) {
        badges.push_back({"留盾 " + std::to_string(unit.blockRetainPercent) + "%",
                          cocos2d::Color4F(0.14f, 0.26f, 0.42f, 0.92f),
                          cocos2d::Color4F(0.50f, 0.78f, 1.00f, 0.95f), theme::kTextBlue});
    }
    if (unit.noxiousFumes > 0) {
        badges.push_back({"毒雾 " + std::to_string(unit.noxiousFumes),
                          cocos2d::Color4F(0.14f, 0.36f, 0.18f, 0.92f),
                          cocos2d::Color4F(0.52f, 0.92f, 0.56f, 0.95f), theme::kTextGreen});
    }
    if (unit.poison > 0) {
        badges.push_back({"中毒 " + std::to_string(unit.poison),
                          cocos2d::Color4F(0.10f, 0.32f, 0.16f, 0.94f),
                          cocos2d::Color4F(0.42f, 0.92f, 0.52f, 0.95f), theme::kTextGreen});
    }
    if (show_attack_counter && attacks_played_this_turn > 0) {
        badges.push_back({"攻击 " + std::to_string(attacks_played_this_turn),
                          cocos2d::Color4F(0.32f, 0.24f, 0.12f, 0.92f),
                          theme::kGoldBorder, theme::kTextGold});
    }

    auto* container = cocos2d::Node::create();
    if (badges.empty()) {
        return container;
    }

    constexpr float kBadgeH = 22.0f;
    constexpr float kGapX = 6.0f;
    constexpr float kGapY = 5.0f;

    struct RowItem {
        cocos2d::Node* node = nullptr;
        float width = 0.0f;
    };
    std::vector<std::vector<RowItem>> rows;
    rows.emplace_back();
    float cur_row_w = 0.0f;

    for (const auto& spec : badges) {
        auto* lbl = theme::createStyledLabel(spec.text, 12.5f, spec.text_color, true);
        const float w = std::max(54.0f, lbl->getContentSize().width + 14.0f);
        auto* pill = cocos2d::Node::create();
        pill->addChild(theme::createBoxNode(cocos2d::Size(w, kBadgeH), spec.fill, spec.border), 0);
        pill->addChild(lbl, 1);
        const auto name = spec.text.substr(0, spec.text.find(' '));
        for (const auto& effect : effectGlossary()) {
            if (effect.name == name) tip->bind(pill, {w, kBadgeH}, spec.text, effect.detail);
        }
        if (name == "攻击") {
            tip->bind(pill, {w, kBadgeH}, spec.text, "本回合已打出的攻击牌张数。下回合开始时清零。");
        } else if (name == "留盾") {
            tip->bind(pill, {w, kBadgeH}, spec.text, "自身回合开始时，按此比例保留格挡，向下取整。");
        }

        if (!rows.back().empty() && cur_row_w + kGapX + w > max_row_width) {
            rows.emplace_back();
            cur_row_w = 0.0f;
        }
        if (!rows.back().empty()) {
            cur_row_w += kGapX;
        }
        rows.back().push_back(RowItem{pill, w});
        cur_row_w += w;
    }

    for (std::size_t r = 0; r < rows.size(); ++r) {
        float row_total = 0.0f;
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            row_total += rows[r][c].width;
            if (c + 1 < rows[r].size()) {
                row_total += kGapX;
            }
        }
        float x = -row_total * 0.5f;
        const float y = -static_cast<float>(r) * (kBadgeH + kGapY);
        for (const auto& item : rows[r]) {
            item.node->setPosition(cocos2d::Vec2(x + item.width * 0.5f, y));
            container->addChild(item.node);
            x += item.width + kGapX;
        }
    }
    return container;
}

std::string phaseText(battle::BattlePhase phase, const battle::PlayerState* player) {
    switch (phase) {
        case battle::BattlePhase::NotStarted:
            return "未开始";
        case battle::BattlePhase::PlayerTurn:
            if (player && player->unit.hp == 0) return "观战中";
            if (player && player->turnEnded) return "等待队友";
            return "你的回合";
        case battle::BattlePhase::EnemyTurn:
            return "敌方回合";
        case battle::BattlePhase::Finished:
            return "战斗结束";
    }
    return "";
}

void drawTargetReticle(cocos2d::DrawNode* draw, float hw, float hh, const cocos2d::Color4F& col,
                       float thickness = 2.5f) {
    constexpr float kArm = 20.0f;
    // Four Slay-the-Spire style corner targeting brackets
    draw->drawSegment(cocos2d::Vec2(-hw, hh), cocos2d::Vec2(-hw + kArm, hh), thickness, col);
    draw->drawSegment(cocos2d::Vec2(-hw, hh), cocos2d::Vec2(-hw, hh - kArm), thickness, col);

    draw->drawSegment(cocos2d::Vec2(hw, hh), cocos2d::Vec2(hw - kArm, hh), thickness, col);
    draw->drawSegment(cocos2d::Vec2(hw, hh), cocos2d::Vec2(hw, hh - kArm), thickness, col);

    draw->drawSegment(cocos2d::Vec2(-hw, -hh), cocos2d::Vec2(-hw + kArm, -hh), thickness, col);
    draw->drawSegment(cocos2d::Vec2(-hw, -hh), cocos2d::Vec2(-hw, -hh + kArm), thickness, col);

    draw->drawSegment(cocos2d::Vec2(hw, -hh), cocos2d::Vec2(hw - kArm, -hh), thickness, col);
    draw->drawSegment(cocos2d::Vec2(hw, -hh), cocos2d::Vec2(hw, -hh + kArm), thickness, col);
}

void drawTargetReticleRect(cocos2d::DrawNode* draw, const cocos2d::Rect& rect,
                           const cocos2d::Color4F& col, float thickness = 3.0f) {
    const cocos2d::Vec2 c(rect.getMidX(), rect.getMidY());
    const float hw = rect.size.width * 0.5f;
    const float hh = rect.size.height * 0.5f;
    constexpr float kArm = 22.0f;
    draw->drawSegment(c + cocos2d::Vec2(-hw, hh), c + cocos2d::Vec2(-hw + kArm, hh), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(-hw, hh), c + cocos2d::Vec2(-hw, hh - kArm), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(hw, hh), c + cocos2d::Vec2(hw - kArm, hh), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(hw, hh), c + cocos2d::Vec2(hw, hh - kArm), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(-hw, -hh), c + cocos2d::Vec2(-hw + kArm, -hh), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(-hw, -hh), c + cocos2d::Vec2(-hw, -hh + kArm), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(hw, -hh), c + cocos2d::Vec2(hw - kArm, -hh), thickness, col);
    draw->drawSegment(c + cocos2d::Vec2(hw, -hh), c + cocos2d::Vec2(hw, -hh + kArm), thickness, col);
}

void drawChevronPiece(cocos2d::DrawNode* draw, const cocos2d::Vec2& tip,
                      const cocos2d::Vec2& left, const cocos2d::Vec2& notch,
                      const cocos2d::Vec2& right, const cocos2d::Color4F& fill,
                      const cocos2d::Color4F& border, float border_w) {
    // Split concave chevron into two convex triangles so DrawNode renders cleanly.
    draw->drawTriangle(tip, left, notch, fill);
    draw->drawTriangle(tip, notch, right, fill);
    draw->drawSegment(tip, left, border_w, border);
    draw->drawSegment(left, notch, border_w, border);
    draw->drawSegment(notch, right, border_w, border);
    draw->drawSegment(right, tip, border_w, border);
}

void drawTargetingArrow(cocos2d::DrawNode* draw, const cocos2d::Vec2& start,
                        const cocos2d::Vec2& end, bool locked) {
    const float dist = start.distance(end);
    if (dist < 18.0f) {
        return;
    }
    const float lift = std::clamp(dist * 0.42f, 95.0f, 235.0f);
    const cocos2d::Vec2 ctrl(start.x * 0.40f + end.x * 0.60f, std::max(start.y, end.y) + lift);

    const auto eval = [&](float t) {
        const float u = 1.0f - t;
        return start * (u * u) + ctrl * (2.0f * u * t) + end * (t * t);
    };
    const auto tangent = [&](float t) {
        cocos2d::Vec2 d = (ctrl - start) * (2.0f * (1.0f - t)) + (end - ctrl) * (2.0f * t);
        if (d.lengthSquared() < 1e-4f) {
            return cocos2d::Vec2(0.0f, 1.0f);
        }
        d.normalize();
        return d;
    };

    const cocos2d::Color4F fill = locked ? cocos2d::Color4F(0.84f, 0.16f, 0.18f, 0.96f)
                                         : cocos2d::Color4F(0.76f, 0.78f, 0.82f, 0.92f);
    const cocos2d::Color4F border = locked ? cocos2d::Color4F(0.24f, 0.04f, 0.06f, 1.0f)
                                           : cocos2d::Color4F(0.18f, 0.20f, 0.25f, 1.0f);

    constexpr int kSegments = 16;
    for (int i = 1; i < kSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSegments);
        const cocos2d::Vec2 p = eval(t);
        const cocos2d::Vec2 dir = tangent(t);
        const cocos2d::Vec2 perp(-dir.y, dir.x);
        const float scale = 0.60f + 0.50f * t;
        const float len = 14.5f * scale;
        const float wid = 12.0f * scale;
        const float notch_back = 4.5f * scale;
        drawChevronPiece(draw, p + dir * len, p - dir * (len * 0.45f) + perp * wid,
                         p - dir * notch_back, p - dir * (len * 0.45f) - perp * wid, fill, border,
                         1.5f);
    }

    const cocos2d::Vec2 dir = tangent(1.0f);
    const cocos2d::Vec2 perp(-dir.y, dir.x);
    drawChevronPiece(draw, end + dir * 10.0f, end - dir * 24.0f + perp * 23.0f,
                     end - dir * 13.0f, end - dir * 24.0f - perp * 23.0f, fill, border, 2.0f);
}

void drawDashedPlayLine(cocos2d::DrawNode* draw, float left_x, float right_x, float y,
                        bool active) {
    const cocos2d::Color4F col = active ? cocos2d::Color4F(0.95f, 0.80f, 0.36f, 0.55f)
                                        : cocos2d::Color4F(0.68f, 0.72f, 0.80f, 0.32f);
    constexpr float kDash = 18.0f;
    constexpr float kGap = 12.0f;
    for (float x = left_x; x < right_x; x += kDash + kGap) {
        draw->drawSegment(cocos2d::Vec2(x, y), cocos2d::Vec2(std::min(x + kDash, right_x), y),
                          active ? 2.0f : 1.4f, col);
    }
}

}  // namespace

cocos2d::Scene* BattleScene::createScene(std::shared_ptr<IBattleSession> session,
                                         FinishedCallback on_finished, bool racing) {
    auto* scene = new (std::nothrow) BattleScene();
    if (scene) scene->racing_ = racing;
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
    coop_ = dynamic_cast<LanBattleSession*>(session_.get());
    on_finished_ = std::move(on_finished);

    session_->setUpdateListener(
        [this](const battle::BattleState& state, const std::vector<battle::BattleEvent>& events) {
            if (coop_ && (coop_->takingOver() || coop_->observing())) {
                active_modal_ = BattleModal::None;
                cancelCardSelection();
            }
            // A teammate's action must not cancel a card awaiting a target.
            if (selected_card_id_) {
                const auto& players = state.players;
                const auto me = std::find_if(players.begin(), players.end(), [this](const auto& p) {
                    return p.unit.id == session_->getLocalPlayerId();
                });
                if (me == players.end() || me->turnEnded || me->unit.hp == 0 ||
                    std::none_of(me->hand.begin(), me->hand.end(), [this](const auto& card) {
                        return card.id == *selected_card_id_;
                    })) {
                    selected_card_id_.reset();
                    card_is_dragging_ = false;
                    hovered_enemy_id_.reset();
                }
            }
            const bool idle = pending_steps_.empty();
            enqueueBattleEvents(pending_steps_, events);
            if (idle) presentNextStep();
        });
    session_->setFeedbackListener([this](const battle::ValidationResult& status) {
        if (status.error != battle::BattleError::None) {
            showFeedback("操作无效：" + status.message, true);
        }
    });

    buildStaticLayout();
    refreshAll();
    if (coop_ && coop_->rejoined()) {
        const auto* player = localPlayer();
        if (player && player->unit.hp <= 0) showFeedback("重连成功，角色已阵亡，正在观战。", false);
        else if (player && player->turnEnded) showFeedback("重连成功，下一回合可行动。", false);
        else showFeedback("重连成功，已恢复你的角色和手牌。", false);
    }
    scheduleUpdate();
    return true;
}

void BattleScene::update(float dt) {
    cocos2d::Scene::update(dt);
    if (!pending_steps_.empty()) {
        step_time_left_ -= dt;
        if (step_time_left_ <= 0.0f) presentNextStep();
    }
    if (session_) {
        session_->poll(dt);
        if (coop_) updateCoopControls();
    }
}

void BattleScene::onExit() {
    pending_steps_.clear();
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

    // Keep feedback above the party, outside the hand and enemy status areas.
    const cocos2d::Vec2 feedback_pos(origin.x + 254.0f, origin.y + 632.0f);
    auto* feedback_bg = theme::createBoxNode(
        cocos2d::Size(462.0f, 44.0f), cocos2d::Color4F(0.06f, 0.08f, 0.12f, 0.82f),
        theme::kPanelBorder);
    feedback_bg->setPosition(feedback_pos);
    addChild(feedback_bg, 7);
    feedback_label_ = theme::createStyledLabel(
        "拖动或点击手牌瞄准打出  ·  右键 / Esc 取消", 16.0f, theme::kTextGold, true);
    feedback_label_->setDimensions(438.0f, 42.0f);
    feedback_label_->setAlignment(cocos2d::TextHAlignment::CENTER, cocos2d::TextVAlignment::CENTER);
    feedback_label_->setPosition(feedback_pos);
    addChild(feedback_label_, 8);

    hud_layer_ = cocos2d::Node::create();
    players_layer_ = cocos2d::Node::create();
    enemies_layer_ = cocos2d::Node::create();
    hand_layer_ = cocos2d::Node::create();
    fx_layer_ = cocos2d::Node::create();
    targeting_layer_ = cocos2d::Node::create();
    targeting_draw_ = cocos2d::DrawNode::create();
    targeting_layer_->addChild(targeting_draw_, 1);
    play_zone_hint_ = theme::createStyledLabel(
        "↑ 移至此区域松开或点击打出  ·  右键 / Esc 取消", 15.0f, theme::kTextGold, true);
    play_zone_hint_->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, playZoneY() + 18.0f));
    play_zone_hint_->setVisible(false);
    targeting_layer_->addChild(play_zone_hint_, 2);
    effect_tip_ = theme::EffectTip::create();
    modal_layer_ = cocos2d::Node::create();
    overlay_layer_ = cocos2d::Node::create();

    addChild(players_layer_, 3);
    addChild(enemies_layer_, 3);
    addChild(hand_layer_, 6);
    addChild(hud_layer_, 7);
    addChild(fx_layer_, 12);
    addChild(targeting_layer_, 15);
    addChild(effect_tip_, 20);
    addChild(modal_layer_, 22);
    addChild(overlay_layer_, 25);
    if (coop_) {
        coop_controls_ = cocos2d::Node::create();
        addChild(coop_controls_, 28);
    }
    setupCardInteractionListeners();
}

void BattleScene::refreshAll() {
    if (!session_) {
        return;
    }

    unit_positions_.clear();
    unit_sprites_.clear();
    enemy_hit_boxes_.clear();
    local_player_hit_box_.reset();

    display_ = session_->getState();
    const auto& log = session_->getLog();
    visible_sequence_ = log.empty() ? 0 : log.back().sequence;
    const auto& state = display_;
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
    // A teammate's move can refresh the scene between pointer-down and release.
    // Keep the original hand node alive until its touch listener receives release.
    if (!(coop_ && card_is_dragging_ && selected_card_id_ && !session_->isFinished())) {
        rebuildHandAndControls();
    }
    rebuildBattleLog();
    rebuildModal();
    rebuildFinishOverlay();

    if (selected_card_id_.has_value() && findHandCard(*selected_card_id_) != nullptr &&
        !session_->isFinished() && active_modal_ == BattleModal::None) {
        rebuildActiveCardNode();
        updateTargetingVisuals();
    } else {
        cancelCardSelection(false);
    }
}

void BattleScene::rebuildTopHud() {
    hud_layer_->removeAllChildren();
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& state = display_;
    const float hud_y = origin.y + visible_size.height - 28.0f;

    auto* bg = theme::createBoxNode(
        cocos2d::Size(visible_size.width, 56.0f), cocos2d::Color4F(0.09f, 0.10f, 0.13f, 0.94f),
        cocos2d::Color4F(0.38f, 0.34f, 0.28f, 1.0f));
    bg->setPosition(cocos2d::Vec2(origin.x + visible_size.width * 0.5f, hud_y));
    hud_layer_->addChild(bg);

    const auto* local_player = localPlayer();
    const std::string mode_tag = racing_ ? "冒险" : coop_ && coop_->detached() ? "本地" :
                                 isCooperative() ? "联机" : "单机";
    const bool observing = coop_ && coop_->observing() && state.phase == battle::BattlePhase::PlayerTurn;
    auto* round_lbl = theme::createStyledLabel(
        "[" + mode_tag + "]  第 " + std::to_string(state.round) + " 回合 · " +
            (observing ? "观战中" : phaseText(state.phase, local_player)),
        18.5f, theme::kTextGold, true);
    round_lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 0.5f));
    round_lbl->setPosition(cocos2d::Vec2(origin.x + 20.0f, hud_y));
    hud_layer_->addChild(round_lbl);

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
            if (!racing_ || local_player->relics.size() == 1) rnode->addChild(rlbl);

            theme::attachCenteredClickHandler(
                rnode, cocos2d::Size(racing_ ? 46.0f : 116.0f, 40.0f),
                [this, rdesc]() {
                    if (pending_steps_.empty()) showFeedback("遗物效果 — " + rdesc, false);
                });
            hud_layer_->addChild(rnode);
            rx += racing_ ? 50.0f : 136.0f;
        }
    }

    auto* effects = theme::createActionButton(
        "效果说明", cocos2d::Size(98, 34), theme::kPanelFillSoft, theme::kPanelBorder,
        theme::kTextBlue, 14, [this]() { openModal(BattleModal::Effects); });
    effects->setPosition(origin.x + visible_size.width - 308, hud_y);
    hud_layer_->addChild(effects);

    auto* log_btn = theme::createActionButton(
        log_visible_ ? "隐藏日志" : "显示日志", cocos2d::Size(98.0f, 34.0f),
        theme::kPanelFillSoft, theme::kPanelBorder, theme::kTextGold, 14.0f, [this]() {
            if (!pending_steps_.empty()) return;
            log_visible_ = !log_visible_;
            refreshAll();
        });
    log_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 196.0f, hud_y));
    hud_layer_->addChild(log_btn);

    auto* quit_btn = theme::createActionButton(
        racing_ ? "退出冒险" : "主菜单", cocos2d::Size(94.0f, 34.0f), theme::kPanelFillSoft, theme::kPanelBorder,
        theme::kTextSecondary, 14.0f, []() {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    quit_btn->setPosition(cocos2d::Vec2(origin.x + visible_size.width - 84.0f, hud_y));
    hud_layer_->addChild(quit_btn);
}

void BattleScene::rebuildPlayers() {
    players_layer_->removeAllChildren();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& players = display_.players;
    const bool two_players = (players.size() >= 2 && !(coop_ && coop_->withdrawn()));

    for (std::size_t i = 0; i < players.size(); ++i) {
        const auto& player = players[i];
        if (coop_ && coop_->withdrawn() == player.unit.id) continue;
        const bool is_local = (player.unit.id == session_->getLocalPlayerId());
        const bool dead = (player.unit.hp <= 0);

        const float x = two_players ? (origin.x + 150.0f + static_cast<float>(i) * 165.0f)
                                    : (origin.x + 258.0f);
        const float y = two_players ? (origin.y + 466.0f - static_cast<float>(i) * 20.0f)
                                    : (origin.y + 450.0f);
        const float sprite_dim = two_players ? 174.0f : 216.0f;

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
        if (is_local && !dead) {
            local_player_hit_box_ = cocos2d::Rect(
                x - sprite_dim * 0.50f, y - sprite_dim * 0.48f, sprite_dim, sprite_dim);
        }

        // Nameplate above hero in co-op (or subtle nameplate)
        std::string label_str = resolveUnitName(player.unit.id);
        if (dead) {
            label_str += " [阵亡]";
        } else if (player.turnEnded && display_.phase == battle::BattlePhase::PlayerTurn) {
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

        // Status badges beneath HP bar (Strength, Dexterity, Vulnerable, Weak, Metallicize, Barricade, NoxiousFumes, Poison, attack counter)
        const float status_y = -sprite_dim * 0.48f - 44.0f;
        const bool show_atk = hasAttackCounterRelic(player.relics) || player.attacksPlayedThisTurn > 0;
        auto* badges = createStatusBadgesRow(
            effect_tip_, player.unit, player.attacksPlayedThisTurn, show_atk,
            two_players ? 160.0f : 344.0f);
        badges->setPosition(cocos2d::Vec2(0.0f, status_y));
        unit_node->addChild(badges, 4);

        // Active Powers line when the player has played Power cards
        if (!player.activePowers.empty()) {
            std::string powers_str = "能力：";
            std::string details;
            for (std::size_t p_idx = 0; p_idx < player.activePowers.size(); ++p_idx) {
                if (p_idx > 0) {
                    powers_str += "、";
                }
                const auto& id = player.activePowers[p_idx].definitionId;
                powers_str += resolveCardName(id);
                if (const auto info = session_->findCardInfo(id)) {
                    if (!details.empty()) details += "\n";
                    details += info->name + "  ·  " + info->description;
                }
            }
            auto* pwr_lbl = theme::createStyledLabel(powers_str, 12.5f, theme::kTextPurple, true);
            pwr_lbl->setPosition(cocos2d::Vec2(0.0f, sprite_dim * 0.52f + 32.0f));
            effect_tip_->bind(pwr_lbl, pwr_lbl->getContentSize(), "已生效的能力", details);
            unit_node->addChild(pwr_lbl, 4);
        }

        players_layer_->addChild(unit_node);
    }
}

void BattleScene::rebuildEnemies() {
    enemies_layer_->removeAllChildren();
    enemy_hit_boxes_.clear();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto& enemies = display_.enemies;
    if (enemies.empty()) {
        return;
    }

    const float center_x = log_visible_ ? (origin.x + 716.0f) : (origin.x + 860.0f);
    // Leave room below the HP bar for badges, even when a card is raised.
    const float center_y = origin.y + 480.0f;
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
        const float sprite_dim = is_boss ? 224.0f : (count == 1 ? 210.0f : 196.0f);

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

        // Golden Slay-the-Spire corner targeting reticle when idle-locked.
        if (!selected_card_id_.has_value() && targeted && !dead) {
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
        if (!dead) {
            enemy_hit_boxes_[enemy.unit.id] = cocos2d::Rect(
                x - (sprite_dim * 0.52f + 14.0f), y - (sprite_dim * 0.50f + 32.0f),
                sprite_dim * 1.04f + 28.0f, sprite_dim * 1.02f + 64.0f);
        }

        if (!dead && enemy.intent) {
            const auto& intent = *enemy.intent;
            const auto text = describeIntent(intent, session_->getLocalPlayerId(), isCooperative());
            auto* intent_node = cocos2d::Node::create();
            intent_node->setPosition(cocos2d::Vec2(0.0f, sprite_dim * 0.52f + 29.0f));

            cocos2d::Color3B color = theme::kTextPrimary;
            if (intent.type == battle::EnemyIntentType::Attack) {
                color = theme::kTextRed;
                const auto& damage = intent.estimatedDamageByTarget;
                if (intent.amount && !damage.empty() &&
                    std::all_of(damage.begin(), damage.end(),
                                [&](int n) { return n < *intent.amount; })) {
                    color = theme::kTextGreen;
                }
            } else if (intent.type == battle::EnemyIntentType::Defend) {
                color = theme::kTextBlue;
            } else if (intent.type == battle::EnemyIntentType::ApplyPoison) {
                color = theme::kTextGreen;
            }

            // Center icon + value as one row, including two separate co-op targets.
            float icon_x = 0.0f;
            if (!text.value.empty()) {
                auto* value = theme::createStyledLabel(
                    text.value, isCooperative() ? 20.0f : 26.0f, color, true);
                const float width = value->getContentSize().width;
                if (width > 152.0f) value->setScale(152.0f / width);
                icon_x = -0.5f * (std::min(width, 152.0f) + 6.0f);
                value->setPosition(cocos2d::Vec2(24.0f, 6.0f));
                intent_node->addChild(value, 2);
            }
            if (auto* icon = theme::createFittedSprite(
                    theme::intentIconPath(intent.type), cocos2d::Size(42.0f, 42.0f))) {
                icon->setPosition(cocos2d::Vec2(icon_x, 6.0f));
                intent_node->addChild(icon);
            }
            auto* move = theme::createStyledLabel(text.caption, 14.0f, theme::kTextGold, true);
            move->setPosition(cocos2d::Vec2(0.0f, -19.0f));
            intent_node->addChild(move, 2);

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

        // Name (+ phase / dead tag) and full v2 status badges beneath HP bar
        std::string enemy_title = resolveUnitName(enemy.unit.id);
        if (dead) {
            enemy_title += " [阵亡]";
        } else if (is_boss || enemy.phaseIndex > 0) {
            enemy_title += " [" + phaseName(enemy.phaseIndex) + "]";
        }
        auto* name_lbl = theme::createStyledLabel(
            enemy_title, 16.0f,
            dead ? theme::kTextSecondary : (enemy.phaseIndex > 0 ? theme::kTextGold : theme::kTextPrimary),
            true);
        name_lbl->setPosition(cocos2d::Vec2(0.0f, -sprite_dim * 0.46f - 44.0f));
        unit_node->addChild(name_lbl, 3);

        if (!dead) {
            auto* badges = createStatusBadgesRow(effect_tip_, enemy.unit, 0, false,
                                                count == 1 ? 230.0f : 196.0f);
            badges->setPosition(cocos2d::Vec2(0.0f, -sprite_dim * 0.46f - 70.0f));
            unit_node->addChild(badges, 4);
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
    hand_card_nodes_.clear();
    if (coop_ && coop_->observing()) return;
    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto* local_player = localPlayer();
    if (local_player == nullptr || local_player->unit.hp == 0) {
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
        std::to_string(local_player->energy) + "/" + std::to_string(display_.rules.energyPerTurn),
        26.0f, local_player->energy > 0 ? theme::kTextPrimary : theme::kTextRed, true);
    orb_root->addChild(energy_lbl, 2);
    auto* energy_title = theme::createStyledLabel("能量", 17.0f, theme::kTextGold);
    energy_title->setPositionY(60);
    orb_root->addChild(energy_title, 2);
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
        draw_node, draw_btn_size, [this]() { openModal(BattleModal::DrawPile); });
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
        15.0f, [this]() { openModal(BattleModal::DiscardPile); });
    discard_btn->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width - 96.0f, origin.y + 92.0f));
    hand_layer_->addChild(discard_btn, 5);

    auto* exhaust_btn = theme::createActionButton(
        "消耗堆 " + std::to_string(local_player->exhaustPile.size()), cocos2d::Size(156.0f, 34.0f),
        cocos2d::Color4F(0.18f, 0.11f, 0.14f, 0.88f), theme::kPanelBorder, theme::kTextSecondary,
        14.0f, [this]() { openModal(BattleModal::ExhaustPile); });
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
        if (const auto preview =
                session_->previewCard(inst.definitionId, display_, selected_enemy_id_);
            preview.has_value()) {
            render.description = preview->description;
            render.tooltipText = preview->tooltip;
            switch (preview->trend) {
                case CardValueTrend::Buffed:
                    render.descriptionColor = theme::kTextGreen;
                    break;
                case CardValueTrend::Debuffed:
                    render.descriptionColor = theme::kTextRed;
                    break;
                case CardValueTrend::Mixed:
                    render.descriptionColor = theme::kTextGold;
                    break;
                case CardValueTrend::Normal:
                    render.descriptionColor = theme::kTextPrimary;
                    break;
            }
        }
        if (info.has_value() && !info->ownerCharacterId.empty()) {
            render.ownerCharacterId = info->ownerCharacterId;
        } else if (isStarterBasicCard(inst.definitionId)) {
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
        const float fan_angle = offset * (n <= 5 ? 2.6f : 1.7f);
        const float arch_y = -(offset * offset) * 2.2f;

        auto* card = theme::createSpireCardNode(render, base_scale, effect_tip_);
        card->setPosition(cocos2d::Vec2(center_x + offset * card_spacing, origin.y + 114.0f + arch_y));
        card->setRotation(fan_angle);
        if (selected) {
            card->setVisible(false);
        }

        const battle::CardInstanceId inst_id = inst.id;
        auto* touch_listener = cocos2d::EventListenerTouchOneByOne::create();
        touch_listener->setSwallowTouches(true);
        touch_listener->onTouchBegan = [this, card, inst_id](cocos2d::Touch* touch,
                                                             cocos2d::Event*) -> bool {
            if (!card->isVisible() || selected_card_id_.has_value() || !pending_steps_.empty() ||
                active_modal_ != BattleModal::None || session_->isFinished()) {
                return false;
            }
            const cocos2d::Vec2 local = card->convertToNodeSpace(touch->getLocation());
            if (local.x >= -118.0f && local.x <= 118.0f && local.y >= -168.0f && local.y <= 168.0f) {
                beginCardPickup(inst_id, touch->getLocation());
                return true;
            }
            return false;
        };
        touch_listener->onTouchMoved = [this, inst_id](cocos2d::Touch* touch, cocos2d::Event*) {
            if (selected_card_id_.has_value() && *selected_card_id_ == inst_id && card_is_dragging_) {
                updatePointerPos(touch->getLocation());
            }
        };
        touch_listener->onTouchEnded = [this, inst_id](cocos2d::Touch* touch, cocos2d::Event*) {
            if (selected_card_id_.has_value() && *selected_card_id_ == inst_id && card_is_dragging_) {
                finishCardInteraction(touch->getLocation(), true);
            }
        };
        touch_listener->onTouchCancelled = [this, inst_id](cocos2d::Touch*, cocos2d::Event*) {
            if (selected_card_id_.has_value() && *selected_card_id_ == inst_id && card_is_dragging_) {
                cancelCardSelection(false);
            }
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch_listener, card);

        hand_card_nodes_[inst_id] = card;
        hand_layer_->addChild(card, static_cast<int>(i) + 1);
    }
}

void BattleScene::rebuildBattleLog() {
    if (!log_visible_ || log_scroll_ == nullptr) {
        return;
    }
    log_scroll_->removeAllChildren();

    const auto& log = session_->getLog();
    const float view_w = log_scroll_->getContentSize().width;
    const float view_h = log_scroll_->getContentSize().height;

    // Do not reveal a later attack or the next hand in the log during playback.
    const auto end = std::upper_bound(log.begin(), log.end(), visible_sequence_,
        [](std::uint64_t sequence, const battle::BattleEvent& event) {
            return sequence < event.sequence;
        });
    const auto end_idx = static_cast<std::size_t>(end - log.begin());
    const std::size_t start_idx = end_idx > 80 ? end_idx - 80 : 0;
    std::vector<cocos2d::Label*> labels;
    labels.reserve(end_idx - start_idx);

    float total_height = 10.0f;
    for (std::size_t i = start_idx; i < end_idx; ++i) {
        const std::string line = formatEventLine(log[i]);
        cocos2d::Color3B line_color = theme::kTextPrimary;
        if (std::holds_alternative<battle::RelicTriggered>(log[i].data) ||
            std::holds_alternative<battle::EnemyPhaseChanged>(log[i].data)) {
            line_color = theme::kTextGold;
        } else if (std::holds_alternative<battle::EnemyIntentChanged>(log[i].data) ||
                   std::holds_alternative<battle::PowerActivated>(log[i].data)) {
            line_color = theme::kTextPurple;
        } else if (std::holds_alternative<battle::StatusChanged>(log[i].data)) {
            line_color = theme::kTextBlue;
        } else if (std::holds_alternative<battle::BattleEnded>(log[i].data) ||
                   std::holds_alternative<battle::VictoryDecided>(log[i].data)) {
            line_color = theme::kTextGreen;
        }
        auto* lbl = theme::createStyledLabel(line, 12.5f, line_color, false);
        lbl->setAnchorPoint(cocos2d::Vec2(0.0f, 1.0f));
        lbl->setDimensions(view_w - 10.0f, 0.0f);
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

void BattleScene::openModal(BattleModal modal) {
    if (!pending_steps_.empty()) return;
    cancelCardSelection(false);
    active_modal_ = (active_modal_ == modal) ? BattleModal::None : modal;
    rebuildModal();
}

void BattleScene::rebuildModal() {
    if (modal_layer_ == nullptr) {
        return;
    }
    modal_layer_->removeAllChildren();
    effect_tip_->setVisible(false);
    if (active_modal_ == BattleModal::None || !session_) {
        return;
    }

    const auto* local_player = localPlayer();
    if (local_player == nullptr) {
        return;
    }

    const std::vector<battle::CardInstance>* pile = nullptr;
    std::string title;
    std::string subtitle;
    switch (active_modal_) {
        case BattleModal::DrawPile:
            pile = &local_player->drawPile;
            title = "抽牌堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "抽牌堆为空时将自动洗混弃牌堆补入；以下展示本堆剩余卡牌";
            break;
        case BattleModal::DiscardPile:
            pile = &local_player->discardPile;
            title = "弃牌堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "已打出与回合末弃置的卡牌会进入弃牌堆，待下次洗牌重抽";
            break;
        case BattleModal::ExhaustPile:
            pile = &local_player->exhaustPile;
            title = "消耗堆（共 " + std::to_string(pile->size()) + " 张）";
            subtitle = "本场战斗中已消耗的卡牌（本场不会再洗回抽牌堆）";
            break;
        case BattleModal::Effects:
            title = "效果说明";
            subtitle = "鼠标悬停在卡牌、状态或已生效的能力上，也能查看说明。";
            break;
        case BattleModal::None:
            return;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const float cx = origin.x + visible_size.width * 0.5f;
    const float cy = origin.y + visible_size.height * 0.5f;

    auto* dimmer = cocos2d::LayerColor::create(cocos2d::Color4B(6, 8, 12, 212));
    modal_layer_->addChild(dimmer, 0);

    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    dimmer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, dimmer);
    auto* mouse = cocos2d::EventListenerMouse::create();
    mouse->onMouseMove = [](cocos2d::EventMouse* event) { event->stopPropagation(); };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, dimmer);

    auto* heading = theme::createStyledLabel(title, 30.0f, theme::kTextGold, true);
    heading->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 50.0f));
    modal_layer_->addChild(heading, 2);

    auto* sub_lbl = theme::createStyledLabel(subtitle, 16.0f, theme::kTextSecondary, true);
    sub_lbl->setPosition(cocos2d::Vec2(cx, origin.y + visible_size.height - 86.0f));
    modal_layer_->addChild(sub_lbl, 2);

    if (active_modal_ == BattleModal::Effects) {
        const auto& effects = effectGlossary();
        const std::size_t rows = (effects.size() + 1) / 2;
        for (float dx : {-283.0f, 283.0f}) {
            auto* panel = theme::createBoxNode({546, 510}, theme::kPanelFill, theme::kPanelBorder);
            panel->setPosition(cx + dx, cy - 15);
            for (std::size_t i = 1; i < rows; ++i) {
                const float y = 255 - i * 85.0f;
                panel->drawSegment({-249, y}, {249, y}, 0.6f, {0.46f, 0.43f, 0.36f, 0.6f});
            }
            modal_layer_->addChild(panel, 1);
        }
        for (std::size_t i = 0; i < effects.size(); ++i) {
            auto* row = cocos2d::Node::create();
            row->setPosition(cx + (i < rows ? -283 : 283), cy + 197.5f - (i % rows) * 85.0f);
            auto* name = theme::createStyledLabel(effects[i].name, 20, theme::kTextGold);
            name->setPositionX(-221);
            row->addChild(name);
            auto* detail = theme::createStyledLabel(effects[i].detail, 17, theme::kTextPrimary, false);
            detail->setDimensions(434, 70);
            detail->setAlignment(cocos2d::TextHAlignment::LEFT, cocos2d::TextVAlignment::CENTER);
            detail->setPositionX(42);
            row->addChild(detail);
            modal_layer_->addChild(row, 2);
        }
    } else if (pile->empty()) {
        auto* empty_lbl = theme::createStyledLabel("当前牌堆为空", 24.0f, theme::kTextSecondary, true);
        empty_lbl->setPosition(cocos2d::Vec2(cx, cy));
        modal_layer_->addChild(empty_lbl, 2);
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
        if (active_modal_ == BattleModal::DrawPile) {
            std::sort(display_cards.begin(), display_cards.end(),
                      [](const battle::CardInstance& a, const battle::CardInstance& b) {
                          return a.definitionId < b.definitionId;
                      });
        }

        const int rows = static_cast<int>((display_cards.size() + kCols - 1) / kCols);
        const float inner_h = std::max(500.0f, static_cast<float>(rows) * kCellH + 20.0f);
        scroll->setInnerContainerSize(cocos2d::Size(1020.0f, inner_h));

        auto* tip = theme::EffectTip::create();
        modal_layer_->addChild(tip, 5);
        for (std::size_t i = 0; i < display_cards.size(); ++i) {
            const auto& inst = display_cards[i];
            const auto info = session_->findCardInfo(inst.definitionId);
            theme::CardRenderSpec render;
            render.id = inst.definitionId;
            render.name = info.has_value() ? info->name : inst.definitionId;
            render.description = info.has_value() ? info->description : "";
            if (info.has_value() && !info->ownerCharacterId.empty()) {
                render.ownerCharacterId = info->ownerCharacterId;
            } else if (isStarterBasicCard(inst.definitionId)) {
                render.ownerCharacterId = local_player->characterId;
            } else {
                render.ownerCharacterId = "";
            }
            render.cost = info.has_value() ? info->cost : 0;
            render.type = info.has_value() ? info->type : battle::CardType::Skill;
            render.isRare = info.has_value() && info->isRare;
            render.exhaust = info.has_value() && info->exhaust;
            render.affordable = true;

            auto* card_node = theme::createSpireCardNode(render, kCardScale, tip, scroll);
            const int col = static_cast<int>(i % kCols);
            const int row = static_cast<int>(i / kCols);
            const float x = 112.0f + static_cast<float>(col) * kCellW;
            const float y = inner_h - 144.0f - static_cast<float>(row) * kCellH;
            card_node->setPosition(cocos2d::Vec2(x, y));
            scroll->addChild(card_node);
        }
        modal_layer_->addChild(scroll, 2);
    }

    auto* close_btn = theme::createActionButton(
        "返回战斗", cocos2d::Size(196.0f, 46.0f), theme::kCrimsonFill, theme::kGoldBorder,
        theme::kTextPrimary, 19.0f, [this]() { openModal(BattleModal::None); });
    close_btn->setPosition(cocos2d::Vec2(cx, origin.y + 44.0f));
    modal_layer_->addChild(close_btn, 3);
}

void BattleScene::updateCoopControls() {
    const auto prompt = coop_->prompt();
    const bool modal = prompt != CoopPrompt::None;
    const int seconds = coop_->countdown();
    const auto actor = coop_->getLocalPlayerId();
    const bool switching = coop_->canSwitch();
    const bool ready = pending_steps_.empty() && !coop_->isFinished();
    std::string status;
    if (ready) {
        if (modal) status = prompt == CoopPrompt::Rejoin ? "rejoin" :
                            prompt == CoopPrompt::Idle ? "idle" : "offline";
        else if (seconds) status = std::to_string(seconds);
        else if (coop_->observing()) status = "observe";
        else if (coop_->takingOver()) status = (switching ? "switch" : "play") + std::to_string(actor);
        else if (coop_->withdrawn() || coop_->detached()) status = "alone";
    }
    if (status == coop_controls_state_) return;
    if (coop_controls_state_ == "rejoin" && !coop_->detached())
        showFeedback("队友已重连，双方各自操作原角色。", false);
    coop_controls_state_ = status;
    coop_controls_->removeAllChildren();
    if (status.empty()) return;

    using namespace theme;
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    auto place = [&](cocos2d::Node* node, float x, float y) {
        node->setPosition(origin + cocos2d::Vec2(x, y));
        coop_controls_->addChild(node);
    };
    if (!modal) {
        std::string text;
        if (seconds) {
            text = coop_->waitingForPeer() ? "等待队友 · 剩余 " : "请行动 · 剩余 ";
            text += std::to_string(seconds) + " 秒";
        } else if (coop_->observing()) {
            text = coop_->withdrawn() ? "你的角色已退场 · 观战中" : "队友已接管 · 观战中";
            showFeedback("本场由队友继续操作，你可以观战至结算。", false);
        } else if (coop_->takingOver()) {
            text = actor == 1 ? "操作中 · 房主" : "操作中 · 客机";
        } else {
            text = coop_->detached() ? "单人继续 · 可重连" : "独自战斗";
        }
        place(createStyledLabel(text, 17, kTextGold, true), switching ? 694 : 772, 692);
        if (switching) {
            place(createActionButton("切换角色", {128, 36}, kBronzeFill, kGoldBorder,
                kTextGold, 17, [this] {
                    if (pending_steps_.empty()) coop_->switchCharacter();
                }), 842, 692);
        }
        return;
    }

    const bool idle = prompt == CoopPrompt::Idle;
    cancelCardSelection();
    effect_tip_->setVisible(false);
    auto* shade = cocos2d::LayerColor::create(cocos2d::Color4B(5, 8, 14, 192));
    coop_controls_->addChild(shade);
    auto* blocker = cocos2d::EventListenerTouchOneByOne::create();
    blocker->setSwallowTouches(true);
    blocker->onTouchBegan = [](cocos2d::Touch*, cocos2d::Event*) { return true; };
    shade->getEventDispatcher()->addEventListenerWithSceneGraphPriority(blocker, shade);
    place(createBoxNode({688, 332}, kPanelFill, kGoldBorder), 640, 360);
    if (prompt == CoopPrompt::Rejoin) {
        const bool dead = !coop_->withdrawn() && coop_->getState().players[1].unit.hp == 0;
        const char* hint = dead ? "队友角色已阵亡，重连后只能观战。" :
            coop_->withdrawn() ? "队友将带着退场时的生命归队，跨回合后需等下一轮行动。" :
            "队友将重新操作自己的角色，保留当前手牌、能量和回合进度。";
        place(createStyledLabel("队友申请重连", 32, kTextGold, true), 640, 457);
        place(createStyledLabel(hint, 19, kTextPrimary), 640, 393);
        place(createStyledLabel("拒绝或超时后，当前进度不变。", 17, kTextSecondary), 640, 354);
        auto answer = [this](CoopChoice choice) {
            if (coop_->prompt() == CoopPrompt::Rejoin) coop_->choose(choice);
        };
        place(createActionButton("同意重连", {216, 54}, kEmeraldFill, kGoldBorder,
            kTextPrimary, 20, [answer] { answer(CoopChoice::Accept); }), 518, 268);
        place(createActionButton("拒绝申请", {216, 54}, kPanelFillSoft, kPanelBorder,
            kTextPrimary, 20, [answer] { answer(CoopChoice::Decline); }), 762, 268);
        return;
    }
    place(createStyledLabel(idle ? "队友已 60 秒未操作" : "队友已离开房间",
                            32, kTextGold, true), 640, 470);
    place(createStyledLabel(coop_->canWithdraw() ? "队友退场后，只有你的角色继续战斗。"
                                                : "你的角色已无法行动，可以接管队友继续战斗。",
                            19, kTextPrimary), 640, 416);
    place(createStyledLabel(idle ? "接管后可切换角色，队友本场转为观战。"
                                 : "退场和接管均保留座位，队友可申请重连。",
                            17, kTextSecondary), 640, 383);
    auto button = [&](const char* label, CoopChoice action, float x, float y, bool primary) {
        place(createActionButton(label, {232, 50}, primary ? kBronzeFill : kPanelFillSoft,
            primary ? kGoldBorder : kPanelBorder, primary ? kTextGold : kTextPrimary, 20,
            [this, action, prompt] {
                if (coop_->prompt() == prompt) coop_->choose(action);
            }), x, y);
    };
    if (coop_->canWithdraw()) button("队友退场", CoopChoice::Withdraw, 510, 320, true);
    button("接管队友角色", CoopChoice::TakeOver, coop_->canWithdraw() ? 770 : 640, 320, true);
    if (idle) button("继续等待", CoopChoice::Wait, 510, 250, false);
    button("退出房间", CoopChoice::Leave, idle ? 770 : 640, 250, false);
}

namespace {
void showCoopReport(cocos2d::Node* box, const LanBattleSession& session, bool victory) {
    using namespace theme;
    using std::to_string;
    const auto& state = session.getState();
    const auto stats = session.report();
    const auto place = [box](cocos2d::Node* n, float x, float y) {
        n->setPosition(x, y);
        box->addChild(n);
    };
    const auto label = [&](const std::string& text, float x, float y, float size,
                           const cocos2d::Color3B& color) {
        place(createStyledLabel(text, size, color), x, y);
    };
    label(victory ? "合作胜利" : "合作落败", 0, 246, 40, victory ? kTextGold : kTextRed);
    const auto total = stats.roles[0].damage + stats.roles[1].damage + stats.poison;
    label("共 " + to_string(state.round) + " 回合     ·     团队伤害 " + to_string(total) +
          "     ·     其中毒伤 " + to_string(stats.poison), 0, 198, 19, kTextSecondary);
    for (int i = 0; i < 2; ++i) {
        const auto& p = state.players[i];
        const auto& s = stats.roles[i];
        const float x = i ? 196 : -196;
        const bool mine = session.seat() == p.unit.id;
        const auto color = mine ? kTextGold : kTextBlue;
        place(createBoxNode({368, 304}, kPanelFillSoft, mine ? kGoldBorder : kPanelBorder), x, 15);
        if (auto* sprite = createFittedSprite(heroSpritePath(p.characterId), {78, 78}))
            place(sprite, x - 119, 117);
        const auto hero = session.findCharacterInfo(p.characterId);
        const std::string seat = i ? "客机" : "房主";
        label((hero ? hero->name : p.characterId) + "    " + seat + (mine ? "（你）" : ""),
              x + 37, 133, 20, color);
        const bool retired = session.withdrawn() == p.unit.id;
        const std::string health = retired ? "已退场" : p.unit.hp <= 0 ? "已阵亡" :
            "生命 " + to_string(p.unit.hp) + " / " + to_string(p.unit.maxHp);
        label(health, x + 37, 98, 17, retired || p.unit.hp <= 0 ? kTextSecondary : kTextGreen);
        auto row = [&](const char* name, std::uint64_t value, float y) {
            label(name, x - 105, y, 18, kTextSecondary);
            label(to_string(value), x + 110, y, 21, kTextPrimary);
        };
        row("直接伤害", s.damage, 52);
        row("获得格挡", s.block, 13);
        row("实际失血", s.lost, -26);
        row("恢复生命", s.healed, -65);
        row("出牌次数", s.cards, -104);
    }
    std::string note;
    if (session.detached()) note = "客机离线    ·    ";
    else if (session.rejoined()) note = "队友已重连    ·    ";
    if (session.withdrawn()) note += session.withdrawn() == 1 ? "房主角色退场" : "客机角色退场";
    else if (session.controller()) note += session.controller() == 1 ? "房主接管角色" : "客机接管角色";
    else note += session.detached() ? "房主独自完成" : "双人合作";
    label(note + "    ·    按角色统计，毒伤计入团队", 0, -170, 17, kTextSecondary);
}
}  // namespace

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
    const cocos2d::Size box_size = coop_ ? cocos2d::Size(820, 590) : cocos2d::Size(460, 224);
    auto* box = cocos2d::Node::create();
    box->setPosition(cocos2d::Vec2(cx, cy));
    box->addChild(theme::createBoxNode(
        box_size, theme::kPanelFill, victory ? theme::kGoldBorder : theme::kPanelBorder));
    overlay_layer_->addChild(box);

    const bool detached = coop_ && coop_->detached();
    if (coop_) {
        showCoopReport(box, *coop_, victory);
    } else {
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
    }

    auto* continue_btn = theme::createActionButton(
        detached ? "返回联机大厅" : isCooperative() ? "返回房间" : "继 续 ▶", cocos2d::Size(204.0f, 50.0f),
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
    continue_btn->setPosition(cocos2d::Vec2(0.0f, coop_ ? -235.0f : -58.0f));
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

void BattleScene::presentNextStep() {
    auto step = std::move(pending_steps_.front());
    pending_steps_.pop_front();
    if (pending_steps_.empty()) {
        const bool was_enemy_turn = display_.phase == battle::BattlePhase::EnemyTurn;
        refreshAll();
        if (was_enemy_turn && display_.phase == battle::BattlePhase::PlayerTurn) {
            const auto* player = localPlayer();
            if (coop_ && coop_->observing()) {
                showFeedback("本场由队友继续操作，你可以观战至结算。", false);
            } else if (player && player->unit.hp == 0) {
                showFeedback("你已阵亡，正在观看队友战斗。", false);
            } else {
                showFeedback("第 " + std::to_string(display_.round) + " 回合，轮到你了。", false);
            }
        }
    } else {
        // The session may already be on the next turn. Keep the previous view
        // and advance it only as far as the action being presented.
        active_modal_ = BattleModal::None;
        cancelCardSelection(false);
        effect_tip_->setVisible(false);
        modal_layer_->removeAllChildren();
        hand_layer_->removeAllChildren();
        hand_card_nodes_.clear();
        unit_positions_.clear();
        unit_sprites_.clear();
        enemy_hit_boxes_.clear();
        local_player_hit_box_.reset();
        applyCombatDisplay(display_, step);
        if (!step.events.empty()) visible_sequence_ = step.events.back().sequence;
        rebuildTopHud();
        rebuildPlayers();
        rebuildEnemies();
        rebuildBattleLog();

        if (step.preview) {
            const auto& action = *step.preview;
            showFeedback(resolveUnitName(action.enemyId) + " 即将" + formatIntentText(action.intent), false);
            step_time_left_ = 0.75f;
        } else {
            showFeedback("敌方行动中…", false);
            step_time_left_ = 0.40f;
        }
    }
    playEventEffects(step.events);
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
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, -12.0f),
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
                        const bool poison = e.cause == battle::HpLossCause::Poison;
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 50.0f),
                                          "-" + std::to_string(e.amount) + (poison ? " 毒伤" : " 生命"),
                                          poison ? theme::kTextGreen : theme::kTextRed, 24.0f, stagger);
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
                [this, &stagger](const battle::PowerActivated& e) {
                    auto pit = unit_positions_.find(e.playerId);
                    if (pit != unit_positions_.end()) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 72.0f),
                                          "启动能力：" + resolveCardName(e.card.definitionId),
                                          theme::kTextPurple, 21.0f, stagger);
                        stagger += 0.10f;
                    }
                },
                [this, &stagger](const battle::StatusChanged& e) {
                    const int diff = e.currentValue - e.previousValue;
                    auto pit = unit_positions_.find(e.targetId);
                    if (diff > 0 && pit != unit_positions_.end()) {
                        const std::string text =
                            (e.type == battle::StatusType::Barricade)
                                ? "壁垒生效"
                                : ("+" + std::to_string(diff) + " " + statusTypeName(e.type));
                        const auto col =
                            (e.type == battle::StatusType::Vulnerable ||
                             e.type == battle::StatusType::Weak)
                                ? theme::kTextPurple
                                : theme::kTextBlue;
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 56.0f),
                                          text, col, 20.0f, stagger);
                        stagger += 0.08f;
                    }
                },
                [this, &stagger](const battle::EnemyPhaseChanged& e) {
                    auto pit = unit_positions_.find(e.enemyId);
                    if (pit != unit_positions_.end()) {
                        spawnFloatingText(pit->second + cocos2d::Vec2(0.0f, 18.0f),
                                          "进入" + phaseName(e.currentPhase),
                                          theme::kTextGold, 23.0f, stagger);
                        stagger += 0.12f;
                    }
                },
                [](const auto&) {}},
            ev.data);
    }
}

float BattleScene::playZoneY() const {
    return cocos2d::Director::getInstance()->getVisibleOrigin().y + 258.0f;
}

const battle::CardInstance* BattleScene::findHandCard(battle::CardInstanceId id) const {
    const auto* local_player = localPlayer();
    if (local_player == nullptr) {
        return nullptr;
    }
    for (const auto& inst : local_player->hand) {
        if (inst.id == id) {
            return &inst;
        }
    }
    return nullptr;
}

std::optional<battle::EntityId> BattleScene::enemyAtPoint(const cocos2d::Vec2& point) const {
    for (const auto& [enemy_id, rect] : enemy_hit_boxes_) {
        if (rect.containsPoint(point)) {
            return enemy_id;
        }
    }
    return std::nullopt;
}

void BattleScene::setupCardInteractionListeners() {
    // 1. Click-held confirmation / cancellation layer (only swallows touches when a card is active
    //    and no longer held by the initial drag gesture).
    auto* confirm_touch = cocos2d::EventListenerTouchOneByOne::create();
    confirm_touch->setSwallowTouches(true);
    confirm_touch->onTouchBegan = [this](cocos2d::Touch* touch, cocos2d::Event*) -> bool {
        if (!selected_card_id_.has_value() || card_is_dragging_ || !pending_steps_.empty() ||
            active_modal_ != BattleModal::None || session_->isFinished()) {
            return false;
        }
        updatePointerPos(touch->getLocation());
        return true;
    };
    confirm_touch->onTouchMoved = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        if (selected_card_id_.has_value() && !card_is_dragging_) {
            updatePointerPos(touch->getLocation());
        }
    };
    confirm_touch->onTouchEnded = [this](cocos2d::Touch* touch, cocos2d::Event*) {
        if (selected_card_id_.has_value() && !card_is_dragging_) {
            finishCardInteraction(touch->getLocation(), false);
        }
    };
    confirm_touch->onTouchCancelled = [this](cocos2d::Touch*, cocos2d::Event*) {
        if (selected_card_id_.has_value() && !card_is_dragging_) {
            cancelCardSelection(false);
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(confirm_touch, targeting_layer_);

    // 2. Mouse hover tracking (aiming arrow / dragged card follow) + Right-click instant cancel.
    auto* mouse = cocos2d::EventListenerMouse::create();
    mouse->onMouseMove = [this](cocos2d::EventMouse* event) {
        if (!selected_card_id_.has_value()) {
            return;
        }
        if (effect_tip_ != nullptr) {
            effect_tip_->setVisible(false);
        }
        updatePointerPos(cocos2d::Vec2(event->getCursorX(), event->getCursorY()));
    };
    mouse->onMouseDown = [this](cocos2d::EventMouse* event) {
        if (event->getMouseButton() == cocos2d::EventMouse::MouseButton::BUTTON_RIGHT &&
            selected_card_id_.has_value()) {
            cancelCardSelection(true);
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, targeting_layer_);

    // 3. Escape key cancels card selection (or closes open modal).
    auto* keyboard = cocos2d::EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](cocos2d::EventKeyboard::KeyCode key, cocos2d::Event*) {
        if (key != cocos2d::EventKeyboard::KeyCode::KEY_ESCAPE) {
            return;
        }
        if (selected_card_id_.has_value()) {
            cancelCardSelection(true);
        } else if (active_modal_ != BattleModal::None) {
            openModal(BattleModal::None);
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
}

void BattleScene::beginCardPickup(battle::CardInstanceId instance_id,
                                  const cocos2d::Vec2& pointer_pos) {
    if (coop_ && (coop_->observing() || coop_->prompt() != CoopPrompt::None)) return;
    const auto* local_player = localPlayer();
    const auto* card = findHandCard(instance_id);
    if (local_player == nullptr || local_player->unit.hp == 0 || card == nullptr) {
        return;
    }
    const auto info = session_->findCardInfo(card->definitionId);
    if (!info.has_value()) {
        return;
    }

    if (effect_tip_ != nullptr) {
        effect_tip_->setVisible(false);
    }

    selected_card_id_ = instance_id;
    card_is_single_target_ = (info->targetType == battle::TargetType::SingleEnemy);
    card_targets_all_enemies_ = info->targetsAllEnemies;
    card_is_dragging_ = true;
    card_press_pos_ = pointer_pos;
    pointer_pos_ = pointer_pos;
    hovered_enemy_id_ = card_is_single_target_ ? enemyAtPoint(pointer_pos) : std::nullopt;
    active_card_preview_enemy_id_ = hovered_enemy_id_;
    active_card_in_play_zone_ = (!card_is_single_target_ && pointer_pos.y >= playZoneY());

    // Hide the fanned copy in-place (do not destroy it while its touch listener owns the drag).
    auto it = hand_card_nodes_.find(instance_id);
    if (it != hand_card_nodes_.end() && it->second != nullptr) {
        it->second->setVisible(false);
    }

    rebuildEnemies();
    rebuildActiveCardNode();
    updateTargetingVisuals();
}

void BattleScene::updatePointerPos(const cocos2d::Vec2& pointer_pos) {
    pointer_pos_ = pointer_pos;
    if (!selected_card_id_.has_value()) {
        return;
    }
    if (effect_tip_ != nullptr) {
        effect_tip_->setVisible(false);
    }

    if (card_is_single_target_) {
        const auto next_enemy = enemyAtPoint(pointer_pos_);
        if (next_enemy != hovered_enemy_id_) {
            hovered_enemy_id_ = next_enemy;
            rebuildActiveCardNode();
        }
    } else {
        const bool in_zone = (pointer_pos_.y >= playZoneY());
        if (in_zone != active_card_in_play_zone_) {
            active_card_in_play_zone_ = in_zone;
            rebuildActiveCardNode();
        }
    }
    updateTargetingVisuals();
}

void BattleScene::finishCardInteraction(const cocos2d::Vec2& release_pos, bool from_drag_release) {
    if (!selected_card_id_.has_value()) {
        return;
    }
    pointer_pos_ = release_pos;
    const auto inst_id = *selected_card_id_;
    const bool single_target = card_is_single_target_;

    // A quick click (without dragging) transitions from drag mode to click-aim / click-hold mode.
    if (from_drag_release && release_pos.distance(card_press_pos_) <= 14.0f) {
        card_is_dragging_ = false;
        if (single_target) {
            hovered_enemy_id_ = enemyAtPoint(release_pos);
        } else {
            active_card_in_play_zone_ = (release_pos.y >= playZoneY());
            // Lift the card smoothly slightly above the cursor so it feels picked up immediately.
            const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
            pointer_pos_.y = std::max(pointer_pos_.y, origin.y + 190.0f);
        }
        rebuildActiveCardNode();
        updateTargetingVisuals();
        return;
    }

    if (single_target) {
        const auto target_enemy = enemyAtPoint(release_pos);
        if (target_enemy.has_value()) {
            selected_enemy_id_ = *target_enemy;
            cancelCardSelection(false);
            battle::BattleCommand cmd;
            cmd.playerId = session_->getLocalPlayerId();
            cmd.operation = battle::PlayCard{inst_id, *target_enemy};
            submitBattleCommand(cmd);
        } else {
            cancelCardSelection(true);
        }
    } else {
        if (release_pos.y >= playZoneY()) {
            cancelCardSelection(false);
            battle::BattleCommand cmd;
            cmd.playerId = session_->getLocalPlayerId();
            cmd.operation = battle::PlayCard{inst_id, std::nullopt};
            submitBattleCommand(cmd);
        } else {
            cancelCardSelection(true);
        }
    }
}

void BattleScene::cancelCardSelection(bool show_notice) {
    const auto prev = selected_card_id_;
    selected_card_id_.reset();
    card_is_single_target_ = false;
    card_targets_all_enemies_ = false;
    card_is_dragging_ = false;
    hovered_enemy_id_.reset();
    active_card_preview_enemy_id_.reset();
    active_card_in_play_zone_ = false;

    if (targeting_draw_ != nullptr) {
        targeting_draw_->clear();
    }
    if (active_card_node_ != nullptr) {
        active_card_node_->removeFromParent();
        active_card_node_ = nullptr;
    }
    if (play_zone_hint_ != nullptr) {
        play_zone_hint_->setVisible(false);
    }
    if (prev.has_value()) {
        auto it = hand_card_nodes_.find(*prev);
        if (it != hand_card_nodes_.end() && it->second != nullptr) {
            it->second->setVisible(true);
        }
        if (enemies_layer_ != nullptr && !display_.enemies.empty()) {
            rebuildEnemies();
        }
        if (show_notice) {
            showFeedback("已取消出牌，卡牌已放回手牌。", false);
        }
    }
}

void BattleScene::rebuildActiveCardNode() {
    if (active_card_node_ != nullptr) {
        active_card_node_->removeFromParent();
        active_card_node_ = nullptr;
    }
    if (!selected_card_id_.has_value() || targeting_layer_ == nullptr) {
        return;
    }
    const auto* local_player = localPlayer();
    const auto* inst = findHandCard(*selected_card_id_);
    if (local_player == nullptr || inst == nullptr) {
        return;
    }
    const auto info = session_->findCardInfo(inst->definitionId);
    const int cost = info.has_value() ? info->cost : 0;
    const bool affordable = (local_player->energy >= cost) && !local_player->turnEnded;

    const auto preview_target =
        card_is_single_target_ ? (hovered_enemy_id_.has_value() ? hovered_enemy_id_ : selected_enemy_id_)
                               : selected_enemy_id_;
    active_card_preview_enemy_id_ = preview_target;

    theme::CardRenderSpec render;
    render.id = inst->definitionId;
    render.name = info.has_value() ? info->name : inst->definitionId;
    render.description = info.has_value() ? info->description : "";
    if (const auto preview = session_->previewCard(inst->definitionId, display_, preview_target);
        preview.has_value()) {
        render.description = preview->description;
        render.tooltipText = preview->tooltip;
        switch (preview->trend) {
            case CardValueTrend::Buffed:
                render.descriptionColor = theme::kTextGreen;
                break;
            case CardValueTrend::Debuffed:
                render.descriptionColor = theme::kTextRed;
                break;
            case CardValueTrend::Mixed:
                render.descriptionColor = theme::kTextGold;
                break;
            case CardValueTrend::Normal:
                render.descriptionColor = theme::kTextPrimary;
                break;
        }
    }
    if (info.has_value() && !info->ownerCharacterId.empty()) {
        render.ownerCharacterId = info->ownerCharacterId;
    } else if (isStarterBasicCard(inst->definitionId)) {
        render.ownerCharacterId = local_player->characterId;
    } else {
        render.ownerCharacterId = "";
    }
    render.cost = cost;
    render.type = info.has_value() ? info->type : battle::CardType::Skill;
    render.isRare = info.has_value() && info->isRare;
    render.exhaust = info.has_value() && info->exhaust;
    render.affordable = affordable;
    render.selected = card_is_single_target_ ? true : active_card_in_play_zone_;

    active_card_node_ = theme::createSpireCardNode(render, card_is_single_target_ ? 0.78f : 0.80f);
    targeting_layer_->addChild(active_card_node_, 3);
}

void BattleScene::updateTargetingVisuals() {
    if (targeting_draw_ == nullptr) {
        return;
    }
    targeting_draw_->clear();
    if (!selected_card_id_.has_value()) {
        if (play_zone_hint_ != nullptr) {
            play_zone_hint_->setVisible(false);
        }
        return;
    }

    const auto visible_size = cocos2d::Director::getInstance()->getVisibleSize();
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    const auto* inst = findHandCard(*selected_card_id_);
    const std::string card_name = inst ? resolveCardName(inst->definitionId) : "卡牌";

    if (card_is_single_target_) {
        targeting_draw_->setLocalZOrder(4);
        if (play_zone_hint_ != nullptr) {
            play_zone_hint_->setVisible(false);
        }
        const cocos2d::Vec2 card_pos(origin.x + 628.0f, origin.y + 150.0f);
        if (active_card_node_ != nullptr) {
            active_card_node_->setPosition(card_pos);
        }
        const cocos2d::Vec2 arrow_start = card_pos + cocos2d::Vec2(0.0f, 122.0f);
        cocos2d::Vec2 arrow_end = pointer_pos_;
        const bool locked = hovered_enemy_id_.has_value();
        if (locked) {
            auto box_it = enemy_hit_boxes_.find(*hovered_enemy_id_);
            if (box_it != enemy_hit_boxes_.end()) {
                drawTargetReticleRect(targeting_draw_, box_it->second, theme::kGoldBorder, 3.2f);
            }
            auto pos_it = unit_positions_.find(*hovered_enemy_id_);
            if (pos_it != unit_positions_.end()) {
                // Blend slightly toward enemy center so the arrow tip locks smoothly onto the target.
                arrow_end = pointer_pos_ * 0.65f + pos_it->second * 0.35f;
            }
        }
        drawTargetingArrow(targeting_draw_, arrow_start, arrow_end, locked);

        if (locked && inst != nullptr) {
            const auto preview =
                session_->previewCard(inst->definitionId, display_, *hovered_enemy_id_);
            if (preview.has_value() && !preview->targetSummary.empty()) {
                showFeedback("《" + card_name + "》→ " + resolveUnitName(*hovered_enemy_id_) +
                                 "：" + preview->targetSummary + "（松开/左键打出，右键取消）",
                             false);
            } else {
                showFeedback("《" + card_name + "》已瞄准 " + resolveUnitName(*hovered_enemy_id_) +
                                 "（松开/左键打出，右键取消）",
                             false);
            }
        } else {
            showFeedback("瞄准敌人打出《" + card_name + "》  ·  松开空处 / 右键 / Esc 取消", false);
        }
    } else {
        targeting_draw_->setLocalZOrder(1);
        const float clamped_x =
            std::clamp(pointer_pos_.x, origin.x + 120.0f, origin.x + visible_size.width - 120.0f);
        const float clamped_y =
            std::clamp(pointer_pos_.y, origin.y + 150.0f, origin.y + visible_size.height - 150.0f);
        if (active_card_node_ != nullptr) {
            active_card_node_->setPosition(cocos2d::Vec2(clamped_x, clamped_y));
        }
        const bool in_zone = (pointer_pos_.y >= playZoneY());
        drawDashedPlayLine(targeting_draw_, origin.x + 190.0f,
                           origin.x + visible_size.width - 190.0f, playZoneY(), in_zone);
        if (play_zone_hint_ != nullptr) {
            play_zone_hint_->setVisible(!in_zone);
        }

        if (in_zone) {
            if (card_targets_all_enemies_) {
                for (const auto& [enemy_id, rect] : enemy_hit_boxes_) {
                    (void)enemy_id;
                    drawTargetReticleRect(targeting_draw_, rect, theme::kGoldBorder, 3.0f);
                }
            } else if (local_player_hit_box_.has_value()) {
                drawTargetReticleRect(targeting_draw_, *local_player_hit_box_, theme::kGoldBorder,
                                      3.0f);
            }
            showFeedback("松开或点击打出《" + card_name + "》  ·  移回下方 / 右键 / Esc 取消", false);
        } else {
            showFeedback("拖到上方战场打出《" + card_name + "》  ·  松开此处 / 右键 / Esc 取消",
                         false);
        }
    }
}

void BattleScene::onCardClicked(battle::CardInstanceId instance_id) {
    const auto origin = cocos2d::Director::getInstance()->getVisibleOrigin();
    beginCardPickup(instance_id, cocos2d::Vec2(origin.x + 628.0f, origin.y + 150.0f));
    card_is_dragging_ = false;
}

void BattleScene::onEnemyClicked(battle::EntityId enemy_id) {
    if (!pending_steps_.empty() || selected_card_id_.has_value()) return;
    selected_enemy_id_ = enemy_id;
    showFeedback("已锁定默认预览目标：" + resolveUnitName(enemy_id), false);
    rebuildEnemies();
    rebuildHandAndControls();
}

void BattleScene::onEndTurnClicked() {
    if (!pending_steps_.empty()) return;
    cancelCardSelection(false);
    battle::BattleCommand cmd;
    cmd.playerId = session_->getLocalPlayerId();
    cmd.operation = battle::EndTurn{};
    submitBattleCommand(cmd);
}

void BattleScene::submitBattleCommand(const battle::BattleCommand& command) {
    const auto result = session_->submitCommand(command);
    if (result.succeeded() && pending_steps_.empty()) {
        showFeedback(isCooperative() ? "操作已提交。" : "操作已结算。", false);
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

bool BattleScene::isCooperative() const {
    return session_->isMultiplayer() || display_.players.size() > 1;
}

const battle::PlayerState* BattleScene::localPlayer() const {
    const auto id = session_->getLocalPlayerId();
    for (const auto& player : display_.players) {
        if (player.unit.id == id) return &player;
    }
    return nullptr;
}

std::string BattleScene::resolveUnitName(battle::EntityId id) const {
    const auto& state = display_;
    for (const auto& player : state.players) {
        if (player.unit.id == id) {
            const auto info = session_->findCharacterInfo(player.characterId);
            std::string name = info.has_value() ? info->name : player.characterId;
            if (coop_ && coop_->takingOver()) {
                name += id == 1 ? " [房主]" : " [客机]";
            } else if (isCooperative()) {
                name += id == session_->getLocalPlayerId() ? " [你]" : " [队友]";
            }
            return name;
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
    return describeIntent(intent, session_->getLocalPlayerId(), isCooperative()).description;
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
                                if (e.card.definitionId.empty())
                                    return resolveUnitName(e.playerId) + " 抽了一张牌";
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
                            [this](const battle::PowerActivated& e) -> std::string {
                                return "[能力激活] " + resolveUnitName(e.playerId) + " 启动《" +
                                       resolveCardName(e.card.definitionId) + "》";
                            },
                            [this](const battle::AttackCountChanged& e) -> std::string {
                                return resolveUnitName(e.playerId) + " 攻击计数 " +
                                       std::to_string(e.previousCount) + " -> " +
                                       std::to_string(e.currentCount);
                            },
                            [this](const battle::StatusChanged& e) -> std::string {
                                if (e.type == battle::StatusType::Barricade) {
                                    return resolveUnitName(e.targetId) +
                                           (e.currentValue > 0 ? " 开启【壁垒】" : " 关闭【壁垒】");
                                }
                                return resolveUnitName(e.targetId) + " " + statusTypeName(e.type) +
                                       " " + std::to_string(e.previousValue) + " -> " +
                                       std::to_string(e.currentValue);
                            },
                            [this](const battle::EnemyPhaseChanged& e) -> std::string {
                                return "[转阶段] " + resolveUnitName(e.enemyId) + " " +
                                       phaseName(e.previousPhase) + " → " + phaseName(e.currentPhase);
                            },
                            [](const battle::VictoryDecided&) -> std::string {
                                return "[胜利判定] 敌方全灭，结算战后遗物";
                            },
                            [](const battle::BattleEnded& e) -> std::string {
                                return e.outcome == battle::BattleOutcome::Victory
                                           ? "=== 战斗胜利 ==="
                                           : "=== 战斗失败 ===";
                            }},
                        event.data);
}

}  // namespace ui
