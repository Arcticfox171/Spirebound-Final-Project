#pragma once

#include "adventure/AdventureRun.h"
#include "adventure/AdventureTypes.h"
#include "cocos2d.h"

#include <memory>

namespace race { class Room; }
namespace ui {

class RewardScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<adventure::AdventureRun> run,
                                       adventure::RewardOffer offer,
                                       std::shared_ptr<race::Room> race = {});

    bool initWithOffer(std::shared_ptr<adventure::AdventureRun> run,
                       adventure::RewardOffer offer);

private:
    std::shared_ptr<adventure::AdventureRun> run_;
    std::shared_ptr<race::Room> race_;
    adventure::RewardOffer offer_;
};

}  // namespace ui
