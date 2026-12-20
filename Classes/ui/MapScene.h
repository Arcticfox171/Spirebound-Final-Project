#pragma once

#include "adventure/AdventureRun.h"
#include "cocos2d.h"

#include <memory>

namespace ui {

class MapScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<adventure::AdventureRun> run);

    bool initWithRun(std::shared_ptr<adventure::AdventureRun> run);

private:
    void buildTopHud();
    void buildMapGraph();
    void enterNode(int node_id);
    void toggleDeckOverlay();

    std::shared_ptr<adventure::AdventureRun> run_;
    cocos2d::Node* deck_overlay_ = nullptr;
    cocos2d::Label* tip_label_ = nullptr;
};

}  // namespace ui
