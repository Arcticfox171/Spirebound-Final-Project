#include "ui/LanLobbyScene.h"

#include "race/SeedRace.h"
#include "ui/MainMenuScene.h"
#include "ui/MapScene.h"
#include "ui/UiTheme.h"
#include "ui/battle/BattleScene.h"
#include "ui/battle/LanBattleSession.h"

#include <type_traits>
#include <utility>

namespace ui {
namespace {

using namespace theme;
using lan::Phase;
using Key = cocos2d::EventKeyboard::KeyCode;

template<class Room>
class LanLobbyScene final : public cocos2d::Scene {
    static constexpr bool racing = std::is_same_v<Room, race::Room>;
public:
    static void open(std::shared_ptr<Room> room, std::string notice = {}) {
        auto* scene = new LanLobbyScene();
        if (!scene->init()) {
            delete scene;
            return;
        }
        scene->autorelease();
        scene->room_ = std::move(room);
        if constexpr (!racing) scene->ip_ = scene->room_->lastHost;
        scene->build();
        scene->notice_->setString(notice);
        cocos2d::Director::getInstance()->replaceScene(scene);
    }

    void update(float) override {
        auto& net = room_->network;
        net.poll();
        const auto& state = net.state();
        if (state.phase == Phase::Playing) {
            unscheduleUpdate();
            if constexpr (racing) {
                auto run = room_->begin();
                if (!run) {
                    net.leave();
                    open(std::make_shared<Room>(), "竞逐初始化失败，请重新加入。");
                    return;
                }
                cocos2d::Director::getInstance()->replaceScene(
                    MapScene::createScene(run, "同种竞逐  ·  自由选路，按积分决胜", room_));
            } else {
                startCoop();
            }
            return;
        }
        if (state.phase != phase_ || state.revision != revision_ ||
            pending_ != net.rejoinPending()) {
            notice_->setString("");
            redraw();
        }
        const auto code = net.takeNotice();
        if (code == "connect_timeout" || code == "connect_failed") {
            notice_->setString("未连通 " + ip_ + " 端口 " + std::to_string(joinPort_) +
                (code == "connect_timeout" ? "，等待 5 秒超时。请核对双方端口和组网地址。" : "，请核对地址、端口和房间状态。"));
            return;
        }
        if (code == "join_timeout") {
            notice_->setString("TCP 已连通，等待游戏握手超时。请确认双方在同一模式并保持游戏窗口打开。");
            return;
        }
        if (!code.empty()) notice_->setString(code == "same_hero_required"
            ? "同种竞逐需要双方使用相同角色。" : roomMessage(code));
    }

private:
    void startCoop() {
        auto session = std::make_shared<LanBattleSession>(
            room_, [room = room_](std::string reason) { open(room, std::move(reason)); });
        if (session->getState().players.empty()) {
            room_->network.leave();
            open(room_, roomMessage("bad_snapshot"));
            return;
        }
        auto* battle = BattleScene::createScene(session, [room = room_](const auto&) {
            if (room->network.isHost() && room->network.state().phase == Phase::Finished)
                room->network.returnToLobby();
            open(room);
        });
        cocos2d::Director::getInstance()->replaceScene(battle);
    }

    void build() {
        auto* director = cocos2d::Director::getInstance();
        const auto origin = director->getVisibleOrigin();
        if (auto* bg = createFullScreenBg("art/bg_main_menu.png", director->getVisibleSize(), origin))
            addChild(bg, -2);
        addChild(cocos2d::LayerColor::create(cocos2d::Color4B(8, 12, 20, 172)), -1);
        body_ = cocos2d::Node::create();
        body_->setPosition(origin);
        addChild(body_);
        notice_ = createStyledLabel("", 19, kTextRed);
        notice_->setPosition(origin + cocos2d::Vec2(640, 48));
        addChild(notice_);
        auto* keys = cocos2d::EventListenerKeyboard::create();
        keys->onKeyPressed = [this](Key key, cocos2d::Event*) {
            if (phase_ != Phase::Offline || room_->network.state().phase != Phase::Offline) return;
            if (racing && key == Key::KEY_F2) {
                joinPort_ = joinPort_ == race::Room::port ? race::Room::alternatePort : race::Room::port;
                redraw();
                return;
            }
            if (key == Key::KEY_ENTER || key == Key::KEY_KP_ENTER) {
                join();
                return;
            }
            if (key == Key::KEY_BACKSPACE && !ip_.empty()) ip_.pop_back();
            if (key == Key::KEY_DELETE) ip_.clear();
            if (ip_.size() < 15) {
                if (key == Key::KEY_PERIOD) ip_ += '.';
                if (key >= Key::KEY_0 && key <= Key::KEY_9)
                    ip_ += static_cast<char>('0' + static_cast<int>(key) - static_cast<int>(Key::KEY_0));
            }
            updateAddress();
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys, this);
        redraw();
        scheduleUpdate();
    }

    void place(cocos2d::Node* node, float x, float y) {
        node->setPosition(x, y);
        body_->addChild(node);
    }

    void text(const std::string& str, float x, float y, float size,
              const cocos2d::Color3B& color = kTextPrimary) {
        auto* label = createStyledLabel(str, size, color);
        if (label->getContentSize().width > 1000) label->setScale(1000 / label->getContentSize().width);
        place(label, x, y);
    }

    void button(const std::string& title, float x, float y, const cocos2d::Color4F& fill,
                std::function<void()> action) {
        place(createActionButton(title, {212, 52}, fill, kGoldBorder, kTextPrimary, 20,
                                 std::move(action)), x, y);
    }

    void updateAddress() {
        address_->setString(ip_.empty() ? "输入房主 IPv4 地址" : ip_ + "_");
        address_->setColor(ip_.empty() ? kTextSecondary : kTextGold);
        notice_->setString("");
    }

    void join() {
        if (ip_.empty()) {
            notice_->setString("请直接用键盘输入房主的 IPv4 地址。");
            return;
        }
        if constexpr (!racing) room_->lastHost = ip_;
        room_->network.join(ip_, joinPort_);
    }

    void showEntry() {
        text(racing ? "同角色、同种子，各自闯塔  ·  双方结束后比分，掉线转为单人冒险"
                    : "与队友连接同一局域网，选择一人创建房间", 640, 568, 21);
        for (float x : {396.f, 884.f})
            place(createBoxNode({456, 326}, kPanelFill, kPanelBorder), x, 356);
        text("我是房主", 396, 462, 27, kTextGold);
        text(racing ? "将房间中显示的本机 IP 发给对手" :
                      "将房间中显示的本机 IP 发给队友", 396, 378, 19);
        text("TCP " + std::to_string(joinPort_) + (racing ? "    双方按 F2 可切换端口" : ""), 396, 338, 17, kTextSecondary);
        button("创建房间", 396, 256, kBronzeFill, [this] { room_->host(joinPort_); });
        text(racing ? "加入竞逐" : "加入队友", 884, 462, 27, kTextBlue);
        place(createBoxNode({364, 54}, kPanelFillSoft, kGoldBorder), 884, 388);
        address_ = createStyledLabel("", 22, kTextGold);
        place(address_, 884, 388);
        updateAddress();
        text("直接输入数字和点，退格修改，回车加入", 884, 326, 16, kTextSecondary);
        button(racing ? "加入房间" : "加入 / 申请重连", 884, 256, kSteelBlueFill, [this] { join(); });
        if (!racing) text("断线后用原设备加入同一房间，房主同意后即可继续战斗。", 640, 163, 17, kTextGold);
        if (racing) {
            text("普通 40  ·  精英 60  ·  营地或事件 30  ·  首领 500  ·  捷径通关额外 190",
                 640, 166, 17, kTextGold);
            text("无伤 +12  ·  速胜 +8（普通 3 / 精英 5 / 首领 8 回合内）  ·  通关血量占比最高 80",
                 640, 138, 16, kTextSecondary);
        }
        button("返回主菜单", 640, racing ? 88 : 116, kPanelFill, [] {
            cocos2d::Director::getInstance()->replaceScene(MainMenuScene::createScene());
        });
    }

    void showPlayers() {
        auto& net = room_->network;
        const auto& state = net.state();
        const int me = net.isHost() ? 0 : 1;
        if (net.isHost()) {
            std::string ips;
            for (const auto& entry : lan::localRoomAddresses()) {
                if (!ips.empty()) ips += "   /   ";
                ips += entry.network + "  " + entry.ip;
            }
            text(ips.empty() ? "未找到可用的 IPv4 地址，请检查网络后重新建房" : "本机 IP    " + ips,
                 640, 568, 20, kTextBlue);
        } else {
            text(racing ? "已加入竞逐  ·  双方选择相同角色后准备" :
                          "已加入房间   ·   与房主共同挑战守护者", 640, 568, 20, kTextBlue);
        }

        for (int i = 0; i < 2; ++i) {
            const auto& player = state.players[i];
            const bool waiting = i == 1 && phase_ == Phase::Waiting;
            const float x = i == 0 ? 396 : 884;
            place(createBoxNode({456, 218}, kPanelFill, i == me ? kGoldBorder : kPanelBorder), x, 415);
            std::string seat = i == 0 ? "P1   房主" : (racing ? "P2   挑战者" : "P2   队友");
            text(seat + (i == me ? "（你）" : ""), x, 486, 22, kTextGold);
            const auto* hero = room_->data->findCharacter(player.character);
            if (hero) {
                if (auto* portrait = createFittedSprite(portraitSpritePath(hero->id), {116, 116}))
                    place(portrait, x - 110, 396);
                text(hero->name, x + 55, 418, 25);
                text(player.ready ? "已准备" : "未准备", x + 55, 371, 19,
                     player.ready ? kTextGreen : kTextSecondary);
            } else {
                text(waiting ? (racing ? "等待对手加入" : "等待队友加入") : "请选择角色",
                     x, 398, 22, kTextSecondary);
            }
        }
        const auto& players = state.players;
        const auto& choices = room_->data->characters();
        for (std::size_t i = 0; i < choices.size(); ++i) {
            const auto& hero = choices[i];
            const float offset = static_cast<float>(i) - (static_cast<float>(choices.size()) - 1) / 2;
            button(hero.name, 640 + 236 * offset, 246,
                   players[me].character == hero.id ? kBronzeFill : kPanelFillSoft,
                   [this, id = hero.id] { room_->network.selectCharacter(id); });
        }

        button("离开房间", 290, 126, kPanelFill, [this] { room_->network.leave(); });
        if (phase_ == Phase::Waiting) {
            text(racing ? "对手加入后即可准备" : "队友加入后即可准备", 730, 126, 20, kTextSecondary);
        } else {
            button(players[me].ready ? "取消准备" : "准备", 640, 126, kEmeraldFill,
                   [this, ready = players[me].ready] { room_->network.setReady(!ready); });
            if (racing && (players[0].character.empty() || players[0].character != players[1].character))
                text("请选择相同角色", 990, 126, 18, kTextGold);
            else if (net.isHost() && players[0].ready && players[1].ready)
                button(racing ? "开始竞逐" : "开始战斗", 990, 126, kCrimsonFill,
                       [this] { room_->network.startBattle(); });
            else
                text(racing ? "由房主开始竞逐" : net.isHost() ? "双方准备后可开战" : "由房主开始战斗",
                     990, 126, 18, kTextSecondary);
        }
    }

    void redraw() {
        address_ = nullptr;
        body_->removeAllChildren();
        const auto& state = room_->network.state();
        pending_ = room_->network.rejoinPending();
        phase_ = state.phase;
        revision_ = state.revision;
        text(racing ? "同种竞逐   TCP " + std::to_string(room_->network.isHost() ? room_->network.port() : joinPort_) : "双人联机合作", 640, 640, 42, kTextGold);
        if (phase_ == Phase::Offline) {
            showEntry();
        } else if (phase_ == Phase::Connecting || phase_ == Phase::Finished) {
            text(pending_ ? "重连申请已发送，等待房主同意…" :
                 phase_ == Phase::Connecting ? "正在连接房主…" : "等待房主返回房间…", 640, 386, 28);
            if (pending_) text("30 秒内未收到答复可再试一次", 640, 332, 19, kTextSecondary);
            button("离开", 640, 246, kPanelFill, [this] { room_->network.leave(); });
        } else {
            showPlayers();
        }
    }

    std::shared_ptr<Room> room_;
    Phase phase_ = Phase::Offline;
    std::uint64_t revision_ = 0;
    cocos2d::Node* body_ = nullptr;
    cocos2d::Label* notice_ = nullptr;
    cocos2d::Label* address_ = nullptr;
    std::string ip_;
    bool pending_ = false;
    std::uint16_t joinPort_ = Room::port;
};

}  // namespace

void openLanLobby() {
    // Persist only the guest installation key, never a copy of the fight.
    auto* settings = cocos2d::UserDefault::getInstance();
    constexpr auto field = "spirebound.coop.rejoin";
    auto key = settings->getStringForKey(field);
    if (!lan::isValidId(key)) {
        key = CoopRoom::newKey();
        settings->setStringForKey(field, key);
        settings->flush();
    }
    LanLobbyScene<CoopRoom>::open(std::make_shared<CoopRoom>(key));
}

void openRaceLobby() {
    LanLobbyScene<race::Room>::open(std::make_shared<race::Room>());
}

}  // namespace ui
