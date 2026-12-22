#pragma once

#include "cocos2d.h"
#include "content/GameplayData.h"

#include <memory>
#include <string>

namespace ui {

class CharacterSelectScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<const content::GameplayData> data);

    bool initWithData(std::shared_ptr<const content::GameplayData> data);

private:
    void rebuildCards();
    void updateSeedDisplay();
    void onStartAdventure();

    std::shared_ptr<const content::GameplayData> data_;
    std::string selected_character_id_;
    std::string seed_input_;
    cocos2d::Node* cards_layer_ = nullptr;
    cocos2d::Label* seed_label_ = nullptr;
    cocos2d::Label* status_label_ = nullptr;
};

}  // namespace ui
