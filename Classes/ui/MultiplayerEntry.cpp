#include "ui/MultiplayerEntry.h"

#include <utility>

namespace ui {

namespace {

MultiplayerEntry::Launcher& launcherStorage() {
    static MultiplayerEntry::Launcher launcher;
    return launcher;
}

}  // namespace

void MultiplayerEntry::setLauncher(Launcher launcher) {
    launcherStorage() = std::move(launcher);
}

bool MultiplayerEntry::isAvailable() {
    return static_cast<bool>(launcherStorage());
}

bool MultiplayerEntry::launch() {
    auto& launcher = launcherStorage();
    if (!launcher) {
        return false;
    }
    launcher();
    return true;
}

}  // namespace ui
