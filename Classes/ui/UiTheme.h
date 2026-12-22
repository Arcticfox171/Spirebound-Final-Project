#pragma once

#include "battle/BattleState.h"
#include "battle/BattleTypes.h"
#include "cocos2d.h"

#include <functional>
#include <string>

namespace ui {

namespace theme {

inline constexpr const char* kFontPath = "fonts/wqy-microhei.ttc";
inline constexpr const char* kFallbackFontName = "Microsoft YaHei";

inline const cocos2d::Color4B kBgDark(18, 22, 34, 255);
inline const cocos2d::Color4F kPanelFill(0.09f, 0.11f, 0.16f, 0.92f);
inline const cocos2d::Color4F kPanelFillSoft(0.14f, 0.17f, 0.25f, 0.94f);
inline const cocos2d::Color4F kPanelBorder(0.46f, 0.43f, 0.36f, 1.0f);
inline const cocos2d::Color4F kGoldBorder(0.95f, 0.78f, 0.34f, 1.0f);
inline const cocos2d::Color4F kCrimsonFill(0.56f, 0.15f, 0.16f, 0.96f);
inline const cocos2d::Color4F kEmeraldFill(0.13f, 0.44f, 0.29f, 0.96f);
inline const cocos2d::Color4F kSteelBlueFill(0.15f, 0.32f, 0.52f, 0.96f);
inline const cocos2d::Color4F kBronzeFill(0.58f, 0.42f, 0.16f, 0.96f);

inline const cocos2d::Color3B kTextPrimary(246, 244, 236);
inline const cocos2d::Color3B kTextSecondary(188, 192, 202);
inline const cocos2d::Color3B kTextGold(248, 214, 120);
inline const cocos2d::Color3B kTextGreen(126, 236, 152);
inline const cocos2d::Color3B kTextRed(248, 114, 108);
inline const cocos2d::Color3B kTextBlue(126, 206, 255);
inline const cocos2d::Color3B kTextPurple(208, 158, 252);
inline const cocos2d::Color3B kTextInk(46, 34, 26);

// Semantic art asset path resolvers (drop-in replaceable under Resources/art/).
std::string heroSpritePath(const std::string& character_id);
std::string portraitSpritePath(const std::string& character_id);
std::string energyOrbPath(const std::string& character_id);
std::string enemySpritePath(const std::string& enemy_id);
std::string relicSpritePath(const std::string& relic_id);
std::string cardArtPath(const std::string& card_id);
std::string cardFramePath(const std::string& character_id, bool is_rare);
std::string intentIconPath(battle::EnemyIntentType type);

// Full-screen background sprite scaled to cover the viewport.
cocos2d::Sprite* createFullScreenBg(const std::string& path,
                                    const cocos2d::Size& visible_size,
                                    const cocos2d::Vec2& origin);

// Creates a sprite fitted proportionally inside max_size (returns nullptr if missing).
cocos2d::Sprite* createFittedSprite(const std::string& path, const cocos2d::Size& max_size);

// Creates a crisp shadowed label for legibility over painterly backgrounds.
cocos2d::Label* createStyledLabel(const std::string& text,
                                  float font_size,
                                  const cocos2d::Color3B& color,
                                  bool with_shadow = true);

// Draws a filled rectangle with a crisp border centered at (0, 0).
cocos2d::DrawNode* createBoxNode(const cocos2d::Size& size,
                                 const cocos2d::Color4F& fill_color,
                                 const cocos2d::Color4F& border_color);

// Creates a clickable rectangular button with centered label and press feedback.
cocos2d::Node* createActionButton(const std::string& text,
                                  const cocos2d::Size& size,
                                  const cocos2d::Color4F& fill_color,
                                  const cocos2d::Color4F& border_color,
                                  const cocos2d::Color3B& text_color,
                                  float font_size,
                                  std::function<void()> on_click);

void attachCenteredClickHandler(cocos2d::Node* node,
                                const cocos2d::Size& size,
                                std::function<void()> on_click,
                                bool swallow_touches = true);

// Creates a Slay-the-Spire-style HP bar (with optional blue block border when block > 0).
cocos2d::Node* createHpBar(const cocos2d::Size& size,
                           int current_hp,
                           int max_hp,
                           const cocos2d::Color4F& bar_color,
                           int block = 0);

// Renders an authentic Slay-the-Spire card (base size 240x340, scaled by `scale`).
struct CardRenderSpec {
    std::string id;
    std::string name;
    std::string description;
    std::string tooltipText;       // Optional hover tooltip override (defaults to explainCardEffects).
    std::string ownerCharacterId;  // "ironclad", "silent", or "" for neutral
    int cost = 0;
    battle::CardType type = battle::CardType::Skill;
    bool isRare = false;
    bool exhaust = false;
    bool affordable = true;
    bool selected = false;
    cocos2d::Color3B descriptionColor = kTextPrimary;
};

// One shared, non-interactive tooltip above the controls in a screen or modal.
class EffectTip final : public cocos2d::Node {
public:
    enum class Placement { AboveCard, BesideUnit, SideMargin };
    CREATE_FUNC(EffectTip);
    bool init() override;
    void useSideMargin(float width) { margin_width_ = width; }
    void bind(cocos2d::Node* target, const cocos2d::Size& size, std::string title,
              std::string text, Placement placement = Placement::BesideUnit,
              cocos2d::Node* viewport = nullptr);

private:
    void show(const cocos2d::Vec2& center, const cocos2d::Size& size,
              const std::string& title, const std::string& text, Placement placement);
    float margin_width_ = 0;
    cocos2d::Label* title_ = nullptr;
    cocos2d::Label* text_ = nullptr;
    cocos2d::DrawNode* background_ = nullptr;
};

cocos2d::Node* createSpireCardNode(const CardRenderSpec& spec, float scale = 1.0f,
                                   EffectTip* tip = nullptr, cocos2d::Node* viewport = nullptr);

}  // namespace theme

}  // namespace ui
