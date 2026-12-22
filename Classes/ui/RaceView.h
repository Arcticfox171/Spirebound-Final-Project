#pragma once

#include "cocos2d.h"
#include "race/SeedRace.h"
#include "ui/battle/IBattleSession.h"

namespace ui {

void attachRaceHud(cocos2d::Scene* scene, const std::shared_ptr<race::Room>& room,
                   const cocos2d::Vec2& position, std::shared_ptr<IBattleSession> battle = {});

cocos2d::Scene* createRaceResult(std::shared_ptr<adventure::AdventureRun> run,
                                 std::shared_ptr<race::Room> room);

}  // namespace ui
