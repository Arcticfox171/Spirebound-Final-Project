#pragma once

#include "battle/BattleEvent.h"
#include "battle/BattleResult.h"
#include "battle/BattleState.h"
#include "cocos2d.h"
#include "ui/CocosGUI.h"
#include "ui/battle/BattlePresentation.h"
#include "ui/battle/IBattleSession.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ui {

namespace theme { class EffectTip; }

// Shared battle UI scene modeled after Slay the Spire Act 1 (Exordium).
// Supports 1-2 players, live-updating enemy intents, fanned Spire cards,
// ordered BattleEvent log, invalid operation feedback, and combat animations.
class BattleScene final : public cocos2d::Scene {
public:
    using FinishedCallback = std::function<void(const battle::BattleState&)>;

    static cocos2d::Scene* createScene(std::shared_ptr<IBattleSession> session,
                                       FinishedCallback on_finished);

    bool initWithSession(std::shared_ptr<IBattleSession> session,
                         FinishedCallback on_finished);

    void update(float dt) override;
    void onExit() override;

private:
    enum class BattleModal {
        None,
        DrawPile,
        DiscardPile,
        ExhaustPile,
        Effects
    };

    void buildStaticLayout();
    void refreshAll();
    void rebuildTopHud();
    void rebuildPlayers();
    void rebuildEnemies();
    void rebuildHandAndControls();
    void rebuildBattleLog();
    void rebuildModal();
    void rebuildFinishOverlay();
    void openModal(BattleModal modal);

    void presentNextStep();
    void playEventEffects(const std::vector<battle::BattleEvent>& events);
    void spawnFloatingText(const cocos2d::Vec2& pos,
                           const std::string& text,
                           const cocos2d::Color3B& color,
                           float font_size = 24.0f,
                           float delay = 0.0f);

    void onCardClicked(battle::CardInstanceId instance_id);
    void onEnemyClicked(battle::EntityId enemy_id);
    void onEndTurnClicked();
    void submitBattleCommand(const battle::BattleCommand& command);

    void showFeedback(const std::string& message, bool is_error);
    bool isCooperative() const;
    const battle::PlayerState* localPlayer() const;
    std::string resolveUnitName(battle::EntityId id) const;
    std::string resolveCardName(const battle::CardId& id) const;
    std::string resolveRelicName(const battle::RelicId& id) const;
    std::string formatIntentText(const battle::EnemyIntent& intent) const;
    std::string formatEventLine(const battle::BattleEvent& event) const;

    std::shared_ptr<IBattleSession> session_;
    FinishedCallback on_finished_;
    battle::BattleState display_;
    std::deque<BattleStep> pending_steps_;
    float step_time_left_ = 0.0f;
    std::uint64_t visible_sequence_ = 0;

    std::optional<battle::CardInstanceId> selected_card_id_ = std::nullopt;
    std::optional<battle::EntityId> selected_enemy_id_ = std::nullopt;
    bool log_visible_ = false;
    bool finish_callback_invoked_ = false;
    BattleModal active_modal_ = BattleModal::None;

    std::unordered_map<battle::EntityId, cocos2d::Vec2> unit_positions_;
    std::unordered_map<battle::EntityId, cocos2d::Node*> unit_sprites_;

    cocos2d::Node* hud_layer_ = nullptr;
    cocos2d::Node* players_layer_ = nullptr;
    cocos2d::Node* enemies_layer_ = nullptr;
    cocos2d::Node* hand_layer_ = nullptr;
    cocos2d::Node* fx_layer_ = nullptr;
    theme::EffectTip* effect_tip_ = nullptr;
    cocos2d::Node* log_panel_root_ = nullptr;
    cocos2d::Node* modal_layer_ = nullptr;
    cocos2d::Node* overlay_layer_ = nullptr;
    cocos2d::Label* feedback_label_ = nullptr;
    cocos2d::ui::ScrollView* log_scroll_ = nullptr;
};

}  // namespace ui
