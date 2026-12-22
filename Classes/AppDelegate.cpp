#include "AppDelegate.h"

#include "ui/LanLobbyScene.h"
#include "ui/MainMenuScene.h"
#include "ui/MultiplayerEntry.h"

namespace {

constexpr float kDesignWidth = 1280.0f;
constexpr float kDesignHeight = 720.0f;
constexpr const char* kWindowTitle = "Spirebound";

}  // namespace

void AppDelegate::initGLContextAttrs() {
    GLContextAttrs gl_context_attrs = {8, 8, 8, 8, 24, 8, 0};
    cocos2d::GLView::setGLContextAttrs(gl_context_attrs);
}

bool AppDelegate::applicationDidFinishLaunching() {
    auto* director = cocos2d::Director::getInstance();
    auto* glview = director->getOpenGLView();
    if (glview == nullptr) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || \
    (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) ||   \
    (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
        glview = cocos2d::GLViewImpl::createWithRect(
            kWindowTitle, cocos2d::Rect(0.0f, 0.0f, kDesignWidth, kDesignHeight),
            1.0f, /*resizable=*/true);
#else
        glview = cocos2d::GLViewImpl::create(kWindowTitle);
#endif
        director->setOpenGLView(glview);
    }

    director->setDisplayStats(false);
    director->setAnimationInterval(1.0f / 60.0f);

    glview->setDesignResolutionSize(kDesignWidth, kDesignHeight,
                                    ResolutionPolicy::SHOW_ALL);

    ui::MultiplayerEntry::setLauncher(ui::openLanLobby);
    auto* scene = ui::MainMenuScene::createScene();
    if (scene == nullptr) {
        return false;
    }

    director->runWithScene(scene);
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    cocos2d::Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground() {
    cocos2d::Director::getInstance()->startAnimation();
}
