#pragma once

#include "adventure/AdventureRun.h"
#include "adventure/AdventureTypes.h"
#include "cocos2d.h"

#include <memory>

namespace ui {

class RewardScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<adventure::AdventureRun> run,
                                       adventure::RewardOffer offer);

    bool initWithOffer(std::shared_ptr<adventure::AdventureRun> run,
                       adventure::RewardOffer offer);

private:
    std::shared_ptr<adventure::AdventureRun> run_;
    adventure::RewardOffer offer_;
};

}  // namespace ui
