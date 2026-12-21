#include "ui/UiTheme.h"

#include <algorithm>
#include <utility>

namespace ui {
namespace theme {

namespace {

bool fileExists(const std::string& path) {
    return cocos2d::FileUtils::getInstance()->isFileExist(path);
}

}  // namespace

std::string heroSpritePath(const std::string& character_id) {
    const std::string path = "art/hero_" + character_id + ".png";
    return fileExists(path) ? path : "art/hero_ironclad.png";
}

std::string portraitSpritePath(const std::string& character_id) {
    const std::string path = "art/portrait_" + character_id + ".png";
    return fileExists(path) ? path : "art/portrait_ironclad.png";
}

std::string energyOrbPath(const std::string& character_id) {
    if (character_id == "silent") {
        return "art/orb_silent.png";
    }
    return "art/orb_ironclad.png";
}

std::string enemySpritePath(const std::string& enemy_id) {
    const std::string path = "art/enemy_" + enemy_id + ".png";
    return fileExists(path) ? path : "art/enemy_jaw_worm.png";
}

std::string relicSpritePath(const std::string& relic_id) {
    const std::string path = "art/relic_" + relic_id + ".png";
    if (fileExists(path)) {
        return path;
    }
    if (fileExists("art/relic_orichalcum.png")) {
        return "art/relic_orichalcum.png";
    }
    return "art/relic_guard_rivet.png";
}

std::string cardArtPath(const std::string& card_id) {
    std::string base_id = card_id;
    if (!base_id.empty() && base_id.back() == '+') {
        base_id.pop_back();
    }
    const std::string path = "art/card_" + base_id + ".png";
    return fileExists(path) ? path : "art/card_strike.png";
}

std::string cardFramePath(const std::string& character_id, bool is_rare) {
    std::string prefix = "art/card_frame_neutral";
    if (character_id == "ironclad") {
        prefix = "art/card_frame_ironclad";
    } else if (character_id == "silent") {
        prefix = "art/card_frame_silent";
    }
    return is_rare ? (prefix + "_rare.png") : (prefix + ".png");
}

std::string intentIconPath(battle::EnemyIntentType type) {
    switch (type) {
        case battle::EnemyIntentType::Attack:
            return "art/intent_attack.png";
        case battle::EnemyIntentType::Defend:
            return "art/intent_defend.png";
        case battle::EnemyIntentType::ApplyPoison:
            return "art/intent_poison.png";
        case battle::EnemyIntentType::Other:
            return fileExists("art/intent_other.png") ? "art/intent_other.png"
                                                      : "art/intent_attack.png";
    }
    return "art/intent_attack.png";
}

cocos2d::Sprite* createFullScreenBg(const std::string& path,
                                    const cocos2d::Size& visible_size,
                                    const cocos2d::Vec2& origin) {
    if (!fileExists(path)) {
        return nullptr;
    }
    auto* sprite = cocos2d::Sprite::create(path);
    if (sprite == nullptr) {
        return nullptr;
    }
    const auto sz = sprite->getContentSize();
    if (sz.width > 0.0f && sz.height > 0.0f) {
        const float scale =
            std::max(visible_size.width / sz.width, visible_size.height / sz.height);
        sprite->setScale(scale);
    }
    sprite->setPosition(
        cocos2d::Vec2(origin.x + visible_size.width * 0.5f, origin.y + visible_size.height * 0.5f));
    return sprite;
}

cocos2d::Sprite* createFittedSprite(const std::string& path, const cocos2d::Size& max_size) {
    if (!fileExists(path)) {
        return nullptr;
    }
    auto* sprite = cocos2d::Sprite::create(path);
    if (sprite == nullptr) {
        return nullptr;
    }
    const auto sz = sprite->getContentSize();
    if (sz.width > 0.0f && sz.height > 0.0f) {
        const float scale = std::min(max_size.width / sz.width, max_size.height / sz.height);
        sprite->setScale(scale);
    }
    return sprite;
}

cocos2d::Label* createStyledLabel(const std::string& text,
                                  float font_size,
                                  const cocos2d::Color3B& color,
                                  bool with_shadow) {
    cocos2d::Label* label = nullptr;
    if (fileExists(kFontPath)) {
        label = cocos2d::Label::createWithTTF(text, kFontPath, font_size);
    }
    if (label == nullptr) {
        label = cocos2d::Label::createWithSystemFont(text, kFallbackFontName, font_size);
    }
    if (label == nullptr) {
        return nullptr;
    }

    label->setColor(color);
    if (with_shadow) {
        if (label->getTTFConfig().fontFilePath == kFontPath && font_size >= 18.0f) {
            label->enableOutline(cocos2d::Color4B(12, 14, 20, 215), 1);
        }
        label->enableShadow(cocos2d::Color4B(0, 0, 0, 210), cocos2d::Size(1.5f, -1.5f), 2);
    }
    return label;
}

cocos2d::DrawNode* createBoxNode(const cocos2d::Size& size,
                                 const cocos2d::Color4F& fill_color,
                                 const cocos2d::Color4F& border_color) {
    auto* draw = cocos2d::DrawNode::create();
    const float hw = size.width * 0.5f;
    const float hh = size.height * 0.5f;
    const cocos2d::Vec2 verts[4] = {
        cocos2d::Vec2(-hw, -hh),
        cocos2d::Vec2(hw, -hh),
        cocos2d::Vec2(hw, hh),
        cocos2d::Vec2(-hw, hh),
    };
    draw->drawPolygon(verts, 4, fill_color, 1.5f, border_color);
    return draw;
}

void attachCenteredClickHandler(cocos2d::Node* node,
                                const cocos2d::Size& size,
                                std::function<void()> on_click,
                                bool swallow_touches) {
    if (node == nullptr || !on_click) {
        return;
    }

    auto* listener = cocos2d::EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(swallow_touches);

    const float hw = size.width * 0.5f;
    const float hh = size.height * 0.5f;

    listener->onTouchBegan = [node, hw, hh](cocos2d::Touch* touch, cocos2d::Event*) -> bool {
        if (!node->isVisible()) {
            return false;
        }
        const cocos2d::Vec2 local = node->convertToNodeSpace(touch->getLocation());
        if (local.x >= -hw && local.x <= hw && local.y >= -hh && local.y <= hh) {
            node->setScale(node->getScale() * 0.96f);
            return true;
        }
        return false;
    };

    listener->onTouchEnded = [node, hw, hh, cb = std::move(on_click)](cocos2d::Touch* touch,
                                                                      cocos2d::Event*) {
        node->setScale(node->getScale() / 0.96f);
        const cocos2d::Vec2 local = node->convertToNodeSpace(touch->getLocation());
        if (local.x >= -hw && local.x <= hw && local.y >= -hh && local.y <= hh) {
            cb();
        }
    };

    listener->onTouchCancelled = [node](cocos2d::Touch*, cocos2d::Event*) {
        node->setScale(node->getScale() / 0.96f);
    };

    node->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, node);
}

cocos2d::Node* createActionButton(const std::string& text,
                                  const cocos2d::Size& size,
                                  const cocos2d::Color4F& fill_color,
                                  const cocos2d::Color4F& border_color,
                                  const cocos2d::Color3B& text_color,
                                  float font_size,
                                  std::function<void()> on_click) {
    auto* container = cocos2d::Node::create();
    container->addChild(createBoxNode(size, fill_color, border_color));

    auto* label = createStyledLabel(text, font_size, text_color, true);
    label->setAlignment(cocos2d::TextHAlignment::CENTER, cocos2d::TextVAlignment::CENTER);
    label->setDimensions(size.width - 16.0f, size.height - 6.0f);
    container->addChild(label);

    attachCenteredClickHandler(container, size, std::move(on_click));
    return container;
}

cocos2d::Node* createHpBar(const cocos2d::Size& size,
                           int current_hp,
                           int max_hp,
                           const cocos2d::Color4F& bar_color,
                           int block) {
    auto* container = cocos2d::Node::create();
    const float ratio =
        max_hp > 0 ? std::clamp(static_cast<float>(current_hp) / static_cast<float>(max_hp),
                                0.0f, 1.0f)
                   : 0.0f;

    const cocos2d::Color4F border =
        block > 0 ? cocos2d::Color4F(0.45f, 0.80f, 1.0f, 1.0f) : kPanelBorder;
    container->addChild(
        createBoxNode(size, cocos2d::Color4F(0.08f, 0.07f, 0.09f, 0.94f), border));

    if (ratio > 0.0f) {
        auto* fill = cocos2d::DrawNode::create();
        const float hw = size.width * 0.5f - 2.0f;
        const float hh = size.height * 0.5f - 2.0f;
        const float right = -hw + (2.0f * hw) * ratio;
        const cocos2d::Color4F active_bar =
            block > 0 ? cocos2d::Color4F(0.24f, 0.54f, 0.78f, 0.95f) : bar_color;
        fill->drawSolidRect(cocos2d::Vec2(-hw, -hh), cocos2d::Vec2(right, hh), active_bar);
        container->addChild(fill);
    }

    auto* text = createStyledLabel(
        std::to_string(current_hp) + " / " + std::to_string(max_hp), 13.5f, kTextPrimary, true);
    container->addChild(text, 2);

    // Classic StS blue shield badge sitting on the left edge of the HP bar when block > 0!
    if (block > 0) {
        auto* badge = cocos2d::Node::create();
        badge->setPosition(cocos2d::Vec2(-size.width * 0.5f - 4.0f, 0.0f));
        if (auto* shield = createFittedSprite("art/icon_block.png", cocos2d::Size(32.0f, 32.0f))) {
            badge->addChild(shield);
        }
        auto* blk_lbl = createStyledLabel(std::to_string(block), 14.0f, kTextPrimary, true);
        badge->addChild(blk_lbl, 2);
        container->addChild(badge, 3);
    }

    return container;
}

cocos2d::Node* createSpireCardNode(const CardRenderSpec& spec, float scale) {
    // Base logical card dimensions match card_frame_*.png: 240 x 340.
    constexpr float kBaseW = 240.0f;
    constexpr float kBaseH = 340.0f;

    auto* root = cocos2d::Node::create();
    root->setScale(scale);

    // Golden outer selection aura
    if (spec.selected) {
        auto* glow = createBoxNode(cocos2d::Size(kBaseW + 12.0f, kBaseH + 12.0f),
                                   cocos2d::Color4F(0.98f, 0.80f, 0.28f, 0.35f),
                                   cocos2d::Color4F(1.0f, 0.88f, 0.36f, 1.0f));
        root->addChild(glow, -1);
    }

    // 1. Card art inside recessed 4:3 window (center y = +46, size 194 x 132)
    if (auto* art = createFittedSprite(cardArtPath(spec.id), cocos2d::Size(192.0f, 130.0f))) {
        art->setPosition(cocos2d::Vec2(0.0f, 45.0f));
        if (!spec.affordable) {
            art->setColor(cocos2d::Color3B(145, 145, 155));
        }
        root->addChild(art, 1);
    }

    // 2. Card frame overlay
    const std::string frame_path = cardFramePath(spec.ownerCharacterId, spec.isRare);
    if (auto* frame = cocos2d::Sprite::create(frame_path)) {
        if (!spec.affordable) {
            frame->setColor(cocos2d::Color3B(165, 165, 175));
        }
        root->addChild(frame, 0);
    } else {
        root->addChild(createBoxNode(cocos2d::Size(kBaseW, kBaseH), kPanelFill, kPanelBorder), 0);
    }

    // Place card art ABOVE frame background, then redraw subtle frame border around art window
    auto* art_border = createBoxNode(
        cocos2d::Size(194.0f, 132.0f), cocos2d::Color4F(0.0f, 0.0f, 0.0f, 0.0f),
        spec.isRare ? kGoldBorder : cocos2d::Color4F(0.58f, 0.54f, 0.48f, 0.95f));
    art_border->setPosition(cocos2d::Vec2(0.0f, 45.0f));
    root->addChild(art_border, 2);

    // 3. Top-left energy cost number inside the circular orb (x = -97, y = +146)
    auto* cost_lbl = createStyledLabel(
        std::to_string(spec.cost), 24.0f, spec.affordable ? kTextPrimary : kTextRed, true);
    cost_lbl->setPosition(cocos2d::Vec2(-97.0f, 146.0f));
    root->addChild(cost_lbl, 4);

    // 4. Card name on top parchment ribbon (y = +133); upgraded "+" cards glow emerald like StS
    const bool upgraded = !spec.name.empty() && spec.name.back() == '+';
    auto* name_lbl = createStyledLabel(
        spec.name, spec.name.size() > 12 ? 17.5f : 19.5f,
        upgraded ? kTextGreen : kTextPrimary, true);
    name_lbl->setPosition(cocos2d::Vec2(8.0f, 133.0f));
    root->addChild(name_lbl, 4);

    // 5. Type ribbon label below art window (y = -24)
    const bool is_power = (spec.type == battle::CardType::Power);
    const cocos2d::Color4F type_fill =
        is_power ? cocos2d::Color4F(0.28f, 0.16f, 0.38f, 0.98f)
                 : cocos2d::Color4F(0.24f, 0.22f, 0.26f, 0.98f);
    const cocos2d::Color4F type_border =
        is_power ? cocos2d::Color4F(0.84f, 0.64f, 0.98f, 0.95f)
                 : cocos2d::Color4F(0.86f, 0.78f, 0.56f, 0.95f);
    auto* type_bg = createBoxNode(
        cocos2d::Size(spec.exhaust ? 98.0f : 86.0f, 23.0f), type_fill, type_border);
    type_bg->setPosition(cocos2d::Vec2(0.0f, -24.0f));
    root->addChild(type_bg, 3);

    std::string type_text = "技能";
    if (spec.type == battle::CardType::Attack) {
        type_text = "攻击";
    } else if (spec.type == battle::CardType::Power) {
        type_text = "能力";
    }
    if (spec.exhaust) {
        type_text += "·消耗";
    }
    auto* type_lbl = createStyledLabel(
        type_text, 12.5f, is_power ? kTextPurple : kTextGold, true);
    type_lbl->setPosition(cocos2d::Vec2(0.0f, -24.0f));
    root->addChild(type_lbl, 4);

    // 6. Card description in bottom dark box (y = -96)
    auto* desc_lbl = createStyledLabel(spec.description, 15.5f, kTextPrimary, false);
    desc_lbl->setDimensions(186.0f, 108.0f);
    desc_lbl->setAlignment(cocos2d::TextHAlignment::CENTER, cocos2d::TextVAlignment::CENTER);
    desc_lbl->setPosition(cocos2d::Vec2(0.0f, -96.0f));
    root->addChild(desc_lbl, 4);

    return root;
}

}  // namespace theme
}  // namespace ui
