#pragma once

#include "adventure/AdventureRun.h"
#include "cocos2d.h"

#include <memory>

namespace ui {

class ResultScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<adventure::AdventureRun> run);

    bool initWithRun(std::shared_ptr<adventure::AdventureRun> run);

private:
    std::shared_ptr<adventure::AdventureRun> run_;
};

}  // namespace ui
