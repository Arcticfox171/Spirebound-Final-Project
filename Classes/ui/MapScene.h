#pragma once

#include "adventure/AdventureRun.h"
#include "cocos2d.h"
#include "ui/UIScrollView.h"

#include <functional>
#include <memory>
#include <optional>

namespace race { class Room; }
namespace ui {

class MapScene final : public cocos2d::Scene {
public:
    static cocos2d::Scene* createScene(std::shared_ptr<adventure::AdventureRun> run,
                                       const std::string& notice = {},
                                       std::shared_ptr<race::Room> race = {});

    bool initWithRun(std::shared_ptr<adventure::AdventureRun> run);

private:
    void buildTopHud();
    void buildMapGraph();
    int nextLayer() const;
    void locateNextLayer();
    void enterNode(int node_id);
    void startBattle(int node_id);
    void bindScroll(cocos2d::ui::ScrollView* scroll,
                    std::function<void(const cocos2d::Vec2&)> on_tap = {});

    void openOverlay();
    void closeOverlay();
    void showDeck(int camp_id = -1);
    void showCamp(int node_id);
    void showEvent(int node_id);
    void showLift(int node_id);
    void finishChoice(bool success, const std::string& notice);

    std::shared_ptr<adventure::AdventureRun> run_;
    std::shared_ptr<race::Room> race_;
    cocos2d::ui::ScrollView* map_scroll_ = nullptr;
    cocos2d::Node* overlay_ = nullptr;
    std::optional<std::size_t> selected_card_;
    cocos2d::Label* tip_label_ = nullptr;
};

}  // namespace ui
