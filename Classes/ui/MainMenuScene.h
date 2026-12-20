#pragma once

#include "cocos2d.h"

#include <string>

namespace ui {

class MainMenuScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();

    bool init() override;

    CREATE_FUNC(MainMenuScene);

private:
    void setStatusMessage(const std::string& message, const cocos2d::Color3B& color);

    cocos2d::Label* status_label_ = nullptr;
};

}  // namespace ui
