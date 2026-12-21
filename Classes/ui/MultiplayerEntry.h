#pragma once

#include <functional>

namespace ui {

// Extension point reserved for Member D (LAN room & co-op synchronization).
// Member D registers a callback that pushes/replaces the LAN lobby scene;
// once the room starts a match, Member D creates a network IBattleSession
// and opens BattleScene::createScene(session, onFinished).
class MultiplayerEntry {
public:
    using Launcher = std::function<void()>;

    static void setLauncher(Launcher launcher);
    [[nodiscard]] static bool isAvailable();
    static bool launch();
};

}  // namespace ui
