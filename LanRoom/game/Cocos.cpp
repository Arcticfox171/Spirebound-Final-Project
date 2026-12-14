#include "Game.h"
#include "cocos2d.h"
#include <cstdlib>

namespace fog {
namespace cc = cocos2d;

static cc::Color4F rgba(Color color) {
    return cc::Color4F(((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f,1);
}

// Game coordinates start in the top left. Cocos scene coordinates start at the bottom.
class CocosCanvas final : public Canvas {
    cc::Node* layer;
    cc::DrawNode* shapes = nullptr;
    string font;
    cc::DrawNode* brush() {
        if (!shapes) {
            shapes = cc::DrawNode::create();
            layer->addChild(shapes);
        }
        return shapes;
    }
public:
    CocosCanvas(cc::Node* node,const string& path) : layer(node),font(path) {}
    void fill(Rect b,Color color) override {
        brush()->drawSolidRect(cc::Vec2(b.x,720-b.y-b.h),cc::Vec2(b.x+b.w,720-b.y),rgba(color));
    }
    void ellipse(float x,float y,float rx,float ry,Color color) override {
        brush()->drawSolidCircle(cc::Vec2(x,720-y),1,0,48,rx,ry,rgba(color));
    }
    void line(Point a,Point b,float width,Color color) override {
        brush()->drawSegment(cc::Vec2(a.x,720-a.y),cc::Vec2(b.x,720-b.y),width/2,rgba(color));
    }
    void polygon(const vector<Point>& points,Color color) override {
        vector<cc::Vec2> vertices;
        for (auto p : points) vertices.emplace_back(p.x,720-p.y);
        brush()->drawSolidPoly(vertices.data(),static_cast<unsigned>(vertices.size()),rgba(color));
    }
    void text(Rect box,const string& value,int size,Color color,bool center,bool bold) override {
        if (value.empty()) return;
        shapes = nullptr; // Preserve interleaved label/shape drawing order.
        auto label = cc::Label::createWithTTF(value,font,static_cast<float>(size));
        if (!label) return;
        label->setAnchorPoint(cc::Vec2(center ? .5f : 0,.5f));
        label->setPosition(box.x+(center ? box.w/2.f : 0),720-box.y-box.h/2.f);
        label->setTextColor(cc::Color4B(rgba(color)));
        if (bold) label->enableBold();
        float width = label->getContentSize().width;
        if (width>box.w) label->setScale(box.w/width);
        layer->addChild(label);
    }
};

class SeaScene final : public cc::Scene {
    Game game;
    string font;
    cc::Node* artwork = nullptr;
public:
    CREATE_FUNC(SeaScene);
    bool init() override {
        if (!Scene::init()) return false;
        const char* file = std::getenv("FOG_FONT");
        font = file ? file : FOG_DEFAULT_FONT;
        if (!cc::FileUtils::getInstance()->isFileExist(font)) {
            cc::log("Set FOG_FONT to a Chinese font file: %s",font.c_str());
            return false;
        }
        artwork = cc::Node::create();
        addChild(artwork);
        game.addresses = "请查看本机局域网 IPv4";
        auto pointer = cc::EventListenerTouchOneByOne::create();
        pointer->onTouchBegan = [](cc::Touch*,cc::Event*) { return true; };
        pointer->onTouchEnded = [this](cc::Touch* touch,cc::Event*) {
            auto p = touch->getLocation();
            game.click(static_cast<int>(p.x),static_cast<int>(720-p.y));
        };
        auto mouse = cc::EventListenerMouse::create();
        mouse->onMouseMove = [this](cc::EventMouse* event) {
            auto p = event->getLocation();
            game.move(static_cast<int>(p.x),static_cast<int>(720-p.y));
        };
        auto keyboard = cc::EventListenerKeyboard::create();
        using Key = cc::EventKeyboard::KeyCode;
        keyboard->onKeyPressed = [this](Key key,cc::Event*) {
            if (key>=Key::KEY_0 && key<=Key::KEY_9)
                game.key(static_cast<char>('0'+static_cast<int>(key)-static_cast<int>(Key::KEY_0)));
            else if (key==Key::KEY_PERIOD) game.key('.');
            else if (key==Key::KEY_BACKSPACE) game.key('\b');
            else if (key==Key::KEY_ENTER || key==Key::KEY_KP_ENTER) game.key('\r');
            else if (key==Key::KEY_ESCAPE) game.key(27);
        };
        auto events = getEventDispatcher();
        events->addEventListenerWithSceneGraphPriority(pointer,this);
        events->addEventListenerWithSceneGraphPriority(mouse,this);
        events->addEventListenerWithSceneGraphPriority(keyboard,this);
        scheduleUpdate();
        return true;
    }
    void update(float) override {
        game.tick();
        if (!game.dirty) return;
        artwork->removeAllChildren();
        CocosCanvas canvas(artwork,font);
        game.draw(canvas);
    }
};

class App final : public cc::Application {
public:
    bool applicationDidFinishLaunching() override {
        auto director = cc::Director::getInstance();
        auto window = cc::GLViewImpl::createWithRect("Fog Lantern",cc::Rect(0,0,1152,648),1,true);
        if (!window) return false;
        director->setOpenGLView(window);
        window->setDesignResolutionSize(1280,720,ResolutionPolicy::SHOW_ALL);
        director->setAnimationInterval(1.0/60);
        auto scene = SeaScene::create();
        if (!scene) return false;
        director->runWithScene(scene);
        return true;
    }
    void applicationDidEnterBackground() override {}
    void applicationWillEnterForeground() override {}
};
} // namespace fog

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE,HINSTANCE,LPSTR,int) {
#else
int main() {
#endif
    fog::App app;
    return app.run();
}
