#pragma once

#include "cocos2d.h"

#include <string>

namespace ui {

class MainMenuScene : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene();

    bool init() override;

    CREATE_FUNC(MainMenuScene);

private:
    void setStatusMessage(const std::string& message);

    cocos2d::Label* status_label_ = nullptr;
};

}  // namespace ui
