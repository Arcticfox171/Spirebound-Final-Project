#include "Game.h"
#include <algorithm>
#include <map>

namespace fog {
namespace {
constexpr Color ink = 0x0c1c2d, paper = 0xfff2cf, gold = 0xf4c16d, muted = 0xa4bcc5;
constexpr Color mint = 0x85e0ca, coral = 0xff937f, panel = 0x12293b, border = 0x375369;
using Clock = std::chrono::steady_clock;

void frame(Canvas& c, Rect box, Color surface, Color edge) {
    c.fill(box,edge);
    c.fill({box.x+2,box.y+2,box.w-4,box.h-4},surface);
}

void health(Canvas& c,int x,int y,int w,int hp,int maximum,Color color) {
    c.fill({x,y,w,7},0x071723);
    if (hp) c.fill({x,y,w*hp/maximum,7},color);
}

string reason(const string& error) {
    static const std::map<string,string> labels = {
        {"listen_failed","建房失败，端口可能已被占用"},
        {"connect_failed","连接失败，请检查房主 IPv4 和端口"},
        {"join_timeout","加入超时，请检查网络或房主地址"},
        {"room_full","房间已满，两名玩家已经到齐"},
        {"version_mismatch","版本不一致，请使用同一版程序"},
        {"peer_closed","对方已离开房间"}, {"peer_timeout","对方连接超时"},
        {"send_failed","连接已中断"}, {"bad_snapshot","收到异常的战斗数据"},
        {"not_your_turn","还没轮到你"}, {"low_energy","能量不足，换张牌试试"},
        {"stale_action","局面已更新，请重新操作"}, {"not_ready","需要双方准备"},
        {"not_your_card","手牌已发生变化"}, {"bad_target","目标无效"}
    };
    auto it = labels.find(error);
    return it == labels.end() ? error : it->second;
}
} // namespace

void Game::go(Page next) {
    current = next;
    history = rules = false;
    hover.clear();
    buttons.clear();
    notice.clear();
    dirty = true;
}

void Game::warn(const string& error) {
    notice = reason(error);
    until = Clock::now() + std::chrono::seconds(4);
    dirty = true;
}

bool Game::host(unsigned short port) {
    if (!room.host(port,engine)) {
        warn(room.takeNotice());
        return false;
    }
    me = 0;
    localPair = port == 0;
    online = true;
    room.selectCharacter("keeper");
    go(Page::Room);
    tick();
    return true;
}

void Game::join(const string& address,unsigned short port) {
    if (!room.join(address,port)) {
        warn(room.takeNotice());
        return;
    }
    online = true;
    me = 1;
    localPair = address == "127.0.0.1" && port != 39527;
    go(Page::Room);
    tick();
}

void Game::tick() {
    if (!notice.empty() && Clock::now() > until) {
        notice.clear();
        dirty = true;
    }
    if (!online) return;
    room.poll();
    auto message = room.takeNotice();
    const auto& state = room.state();
    if (phase != state.phase || revision != state.revision) {
        revision = state.revision;
        phase = state.phase;
        dirty = true;
        if (phase == lan::Phase::Offline) {
            online = false;
            go(Page::Menu);
        } else if (phase == lan::Phase::Playing || phase == lan::Phase::Finished) {
            if (!View::decode(state.battleView,view)) {
                room.leave();
                online = false;
                go(Page::Menu);
                warn("bad_snapshot");
                return;
            }
            Page next = view.over() ? Page::Result : Page::Fight;
            if (current != next) go(next);
        } else {
            if (current != Page::Room) go(Page::Room);
            if (phase == lan::Phase::Lobby && state.players[me].character.empty())
                room.selectCharacter("keeper");
        }
    }
    if (!message.empty()) warn(message);
}

void Game::play(const string& command) {
    if (online) {
        room.act(command);
        tick();
        return;
    }
    const auto error = engine.act(lan::Seat::Host,command);
    if (!error.empty()) { warn(error); return; }
    view = engine.view(0);
    if (view.over()) go(view.won() && view.enemy != 2 ? Page::Reward : Page::Result);
    dirty = true;
}

void Game::dispatch(const string& cmd) {
    dirty = true;
    notice.clear();
    if (cmd == "menu") {
        room.leave();
        phase = lan::Phase::Offline;
        revision = 0;
        online = false;
        me = 0;
        go(Page::Menu);
    } else if (cmd == "solo") {
        me = 0;
        go(Page::Routes);
    } else if (cmd == "west" || cmd == "east") {
        engine.solo(cmd == "west" ? 0 : 1);
        view = engine.view(0);
        go(Page::Fight);
    } else if (cmd == "host") host();
    else if (cmd == "pair" && openPair) openPair();
    else if (cmd == "join") go(Page::Join);
    else if (cmd == "connect") join(ip);
    else if (cmd == "clear") ip.clear();
    else if (cmd == "local") ip = "127.0.0.1";
    else if (cmd == "ready") room.setReady(!room.state().players[me].ready);
    else if (cmd == "start") room.startBattle();
    else if (cmd == "again") room.returnToLobby();
    else if (cmd == "low_energy" || cmd == "not_your_turn") warn(cmd);
    else if (cmd == "log") { history = true; logOffset = 0; }
    else if (cmd == "older") logOffset += 9;
    else if (cmd == "newer") logOffset -= 9;
    else if (cmd == "rules") rules = true;
    else if (cmd == "close") history = rules = false;
    else if (cmd == "end" || cmd.compare(0,5,"play ") == 0) play(cmd);
    else if (cmd.compare(0,6,"prize ") == 0 && engine.reward(cmd.back()-'0')) {
        view = engine.view(0);
        go(Page::Fight);
    }
    tick();
}

string Game::at(int x,int y) const {
    for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
        if (it->box.contains(x,y)) return it->action;
    return {};
}

void Game::move(int x,int y) {
    auto next = at(x,y);
    if (next != hover) { hover = next; dirty = true; }
}

void Game::click(int x,int y) {
    auto action = at(x,y);
    if (!action.empty()) dispatch(action);
}

void Game::key(char ch) {
    if (ch == 27) { dispatch(history || rules ? "close" : "menu"); return; }
    if (history || rules) return;
    if (current == Page::Join) {
        if (ch == '\r') { dispatch("connect"); return; }
        if (ch == '\b' && !ip.empty()) ip.pop_back();
        if (((ch >= '0' && ch <= '9') || ch == '.') && ip.size() < 15) ip += ch;
        dirty = true;
    }
}

void Game::button(Canvas& c,Rect box,const string& label,const string& action,bool primary,bool enabled) {
    const bool hot = enabled && action == hover;
    const Color surface = primary ? (hot ? 0xffda8e : gold) : (hot ? 0x254860 : panel);
    frame(c,box,enabled ? surface : 0x203341,enabled ? (hot || primary ? paper : border) : border);
    c.text(box,label,box.h > 49 ? 22 : 17,enabled ? (primary ? ink : paper) : 0x8397a0,true,primary);
    if (enabled) buttons.push_back({box,action});
}

void Game::card(Canvas& c,int x,int y,int kind,const string& action,bool enabled) {
    const auto& item = cards[kind];
    bool hot = enabled && hover == action;
    Rect box{x,y,180,192};
    if (hot) y-=9;
    Color accent = item.poison ? mint : item.guard ? 0x87cbef : 0xffb578;
    c.fill({x+3,y+5,180,192},0x061625);
    frame(c,{x,y,180,192},hot ? 0x254357 : 0x142f43,hot ? paper : enabled ? accent : border);
    c.fill({x+3,y+3,174,4},accent);
    c.ellipse(x+24,y+29,16,16,enabled ? accent : border);
    c.text({x+7,y+12,34,34},to_string(item.cost),20,enabled ? ink : paper,true,true);
    c.text({x+45,y+10,117,37},item.name,22,paper,true,true);
    emblem(c,kind,x+90,y+89,1);
    c.text({x+3,y+126,174,31},item.effect,16,paper,true);
    c.text({x+4,y+155,172,29},item.poison ? "施毒" : item.guard ? "防御" : "攻击",15,accent,true);
    buttons.push_back({box,enabled ? action : view.active == me ? "low_energy" : "not_your_turn"});
}

void Game::drawRoom(Canvas& c) {
    const auto& state = room.state();
    bool joined = phase == lan::Phase::Lobby;
    bool connecting = phase == lan::Phase::Connecting;
    frame(c,{160,60,960,598},ink,border);
    c.text({212,86,630,56},connecting ? "正在连接…" : "双人航舱",34,paper,false,true);
    button(c,{932,94,134,42},"离开房间","menu");
    string endpoint = me == 0 ? "房主地址  " + addresses : "已选席位  P2";
    if (localPair) endpoint = "同机双窗联调    /    127.0.0.1";
    c.text({214,146,862,34},endpoint + "     /     TCP  " + to_string(room.port()),18,mint);
    for (int i=0;i<2;++i) {
        const auto& p = state.players[i];
        int x = 214+i*440;
        bool here = !p.character.empty();
        frame(c,{x,204,412,246},panel,i == me ? gold : border);
        if (here) keeper(c,x+100,410,0.78f,i==1);
        c.text({x+202,243,198,33},string(i ? "P2   队友" : "P1   房主") + (i==me ? " · 你" : ""),18,muted);
        c.text({x+202,282,198,54},here ? "引灯人" : "等待加入",28,paper,false,true);
        c.text({x+202,346,198,34},here ? (p.ready ? "已准备" : "未准备") : "空席",19,p.ready ? mint : muted);
    }
    c.text({211,463,857,50},"合作目标   /   沉钟之主  ·  148 生命     P1 先行，P2 结束后敌方攻击全队",18,paper,true);
    button(c,{287,534,304,58},state.players[me].ready ? "取消准备" : "准备出航","ready",true,
           joined && !state.players[me].character.empty());
    bool both = joined && state.players[0].ready && state.players[1].ready;
    if (!me) button(c,{612,534,357,58},"开始战斗","start",both,both);
    else c.text({612,534,357,58},"等待房主开始战斗",19,muted,true);
    c.text({212,603,856,32},joined ? "双方准备后由房主开战" : connecting ? "连接超时后可重新加入" : "请队友在「加入房间」中输入房主的局域网 IPv4",16,muted,true);
}

void Game::fight(Canvas& c) {
    const auto& v = view;
    bool turn = v.active == me;
    c.fill({0,0,1280,66},ink);
    c.text({32,10,370,46},online ? "双人远航   /   终点海域" : v.enemy == 2 ? "第一章   /   终点海域  2/2" : "第一章   /   近岸航道  1/2",20,paper,false,true);
    c.text({410,10,369,46},"第 " + to_string(v.round) + " 回合     ·     " + (turn ? "你的行动" : "队友行动中"),21,turn ? gold : muted,true,true);
    button(c,{805,13,136,40},"战斗记录","log");
    button(c,{957,13,136,40},"能力与遗物","rules");
    button(c,{1109,13,138,40},"退出航行","menu");
    for (int i=0; i<v.count; ++i) {
        int x = v.count == 1 ? 168 : 38+i*253;
        const auto& p = v.party[i];
        frame(c,{x,91,238,88},ink,i==v.active ? gold : border);
        c.text({x+12,95,216,34},"P"+to_string(i+1)+"  引灯人"+(i==me ? " · 你" : "")+"    "+to_string(p.hp)+"/42",17,paper);
        health(c,x+12,131,214,p.hp,42,0x60d1b0);
        c.text({x+12,142,215,31},"护盾 "+to_string(p.shield)+"      能量 "+to_string(p.energy)+"/3",16,muted);
        keeper(c,x+100,364,0.93f,i==1);
    }
    frame(c,{839,83,394,109},ink,border);
    c.text({853,86,360,33},string(enemies[v.enemy])+"    "+to_string(v.hp)+"/"+to_string(v.maximum)+
           "    盾 "+to_string(v.shield)+"    毒 "+to_string(v.poison),18,paper,false,true);
    health(c,854,122,362,v.hp,v.maximum,coral);
    string plan = string("意图   ") + (online ? "全体伤害 " : "伤害 ") + to_string(v.attack);
    if (v.defend) plan += "   ·   自身护盾 +" + to_string(v.defend);
    c.text({854,137,364,45},plan,18,coral);
    creature(c,v.enemy,1034,375,v.enemy==2 ? 0.74f : 0.92f);
    c.fill({0,389,1280,331},ink);
    c.fill({0,389,1280,2},border);
    const auto& p = v.party[me];
    c.text({32,399,270,52},"能量  "+to_string(p.energy)+" / 3",23,gold,false,true);
    for (int i=0;i<3;++i) c.ellipse(186+25*i,425,8,8,i<p.energy ? gold : border);
    c.text({307,401,660,48},v.log.empty() ? "" : v.log.back(),18,mint,true);
    c.text({997,400,265,50},"抽牌堆  "+to_string(p.draw)+"      弃牌堆  "+to_string(p.discard),17,muted,true);
    for (int i=0; i<static_cast<int>(v.hand.size()); ++i) {
        const auto& copy = v.hand[i];
        const auto& item = cards[copy.kind];
        string target = item.damage || item.poison ? " enemy" : " self";
        card(c,30+194*i,465,copy.kind,"play "+to_string(copy.id)+target,turn && item.cost<=p.energy);
    }
    if (v.hand.empty()) c.text({35,489,930,112},turn ? "手牌已用完，结束回合即可继续" : "等待队友完成行动",23,muted,true);
    c.text({996,463,260,43},"潮汐扣   /   墨晶瓶",18,gold,true);
    c.text({987,505,278,37},"追光  ·  对中毒目标伤害 +2",16,mint,true);
    button(c,{1010,573,239,70},turn ? "结束回合" : "等待队友","end",true,turn);
    c.text({31,670,1204,35},turn ? "点击可用手牌直接施放    ·    防御牌作用于自己，攻击与中毒自动指向敌方" : "队友回合中，可查看战斗记录与双方状态",16,muted);
}

void Game::overlay(Canvas& c) {
    buttons.clear();
    frame(c,{202,79,876,563},ink,gold);
    c.text({254,108,610,60},history ? "战斗记录" : "引灯人  /  航行手册",30,paper,false,true);
    button(c,{901,111,128,43},"关闭","close");
    if (history) {
        int end = static_cast<int>(view.log.size())-logOffset;
        int top = std::max(0,end-9);
        for(int i=top;i<end;++i)
            c.text({256,177+40*(i-top),766,38},view.log[i],19,i==end-1 ? gold : muted);
        button(c,{258,560,156,45},"更早","older",false,top>0);
        button(c,{428,560,156,45},"更新","newer",false,logOffset>0);
    } else {
        const char* tips[] = {
            "追光   /   攻击已中毒的敌人时，额外造成 2 点伤害。",
            "潮汐扣   /   开战获得 5 点护盾。结束行动时，每剩 1 点能量获得 2 点护盾。",
            "墨晶瓶   /   每次用牌施毒，额外叠加 1 层中毒。",
            "每轮抽 5 张牌、恢复 3 点能量。结束行动后弃掉余牌，抽牌堆空时洗牌。",
            "护盾先抵消伤害。敌人行动后清空玩家护盾，敌方旧盾在其行动前清空。",
            "毒发先于敌人行动，按层数直接扣生命，随后减 1 层。敌方半血时留意意图。",
            "双人依次行动，共用敌人。任意一人倒下，全队失败。",
            "单人先选择一条航路，胜利后选一张新卡，再迎战首领。"
        };
        for(int i=0;i<8;++i)
            c.text({254,185+52*i,774,45},tips[i],18,i<3 ? mint : paper);
    }
}

void Game::draw(Canvas& c) {
    buttons.clear();
    dirty = false;
    coast(c,current == Page::Menu);
    if (current == Page::Menu) {
        c.text({70,77,367,34},"F O G    /    L A N T E R N",17,gold,false,true);
        c.text({63,119,410,104},"雾海引灯",73,paper,false,true);
        c.text({72,229,390,42},"穿过沉钟海峡，点亮最后一座灯塔。",18,muted);
        button(c,{72,312,352,64},"单人远航","solo",true);
        button(c,{72,392,169,55},"创建房间","host");
        button(c,{255,392,169,55},"加入房间","join");
        if (openPair) button(c,{72,463,352,55},"同机双窗联调","pair");
        button(c,{72,openPair ? 534 : 463,352,48},"航行手册","rules");
        c.text({74,630,370,32},"第一章    /    沉钟海峡",16,mint);
    } else if (current == Page::Room) drawRoom(c);
    else if (current == Page::Join) {
        frame(c,{291,140,698,443},ink,border);
        c.text({346,181,560,63},"加入房间",36,paper,false,true);
        c.text({349,254,593,43},"直接键入房主 IPv4 地址   ·   TCP 39527",19,muted);
        frame(c,{350,314,580,70},panel,gold);
        c.text({373,320,525,59},ip+"_",30,paper);
        button(c,{350,401,196,41},"使用本机地址","local");
        button(c,{560,401,118,41},"清空","clear");
        button(c,{350,477,182,56},"返回","menu");
        button(c,{550,477,380,56},"连接房主","connect",true,!ip.empty());
    } else if (current == Page::Routes) {
        c.text({68,43,850,66},"第一章    /    选择航线",35,paper,false,true);
        button(c,{1081,55,132,43},"返回","menu");
        c.text({71,112,990,36},"引灯人  ·  42 生命  ·  10 张初始牌  ·  潮汐扣与墨晶瓶已装备",19,mint);
        for(int i=0;i<2;++i) {
            int x=117+i*552;
            frame(c,{x,184,491,402},ink,border);
            creature(c,i,x+247,376,0.88f);
            c.text({x+10,387,471,46},i ? "浮光鳐    /    44 生命" : "锈潮蟹    /    38 生命",23,paper,true,true);
            c.text({x+10,438,471,36},i ? "生命降至一半后，攻击升至 12 点" : "交替猛击和架盾，适合用中毒穿透防御",17,muted,true);
            button(c,{x+66,493,359,61},i ? "进入萤海航道" : "进入碎礁航道",i ? "east" : "west",true);
        }
        c.text({100,618,1080,52},"沿途战斗    →    选取一张新卡并恢复 8 点生命    →    首领「沉钟之主」",20,gold,true);
    } else if (current == Page::Fight) fight(c);
    else if (current == Page::Reward) {
        frame(c,{203,92,874,534},ink,border);
        c.text({243,125,794,65},"穿过浅海",39,paper,true,true);
        c.text({232,202,816,45},"选一张卡加入牌组，它将在首领战首轮上手。生命恢复 8 点，至多 42 点。",18,mint,true);
        for (int i=0;i<3;++i) card(c,306+i*244,277,Bloom+i,"prize "+to_string(Bloom+i),true);
        c.text({225,485,830,45},"下一站    /    沉钟之主    ·    78 生命",20,gold,true);
        button(c,{547,548,186,43},"查看战斗记录","log");
    } else if (current == Page::Result) {
        frame(c,{286,118,708,484},ink,gold);
        c.text({311,158,658,48},online ? "双人合作  /  结算" : "单人远航  /  结算",20,mint,true);
        c.text({302,217,676,94},view.won() ? "灯塔重燃" : "迷失雾海",52,paper,true,true);
        c.text({300,323,680,44},string(enemies[view.enemy])+"    ·    "+to_string(view.round)+" 回合    ·    剩余生命 "+to_string(view.party[me].hp),20,muted,true);
        button(c,{401,393,226,54},"战斗记录","log");
        button(c,{650,393,226,54},"返回主菜单","menu");
        if (online && me==1) c.text({348,474,584,60},"等待房主返回房间，可再次准备",19,gold,true);
        else button(c,{401,474,475,60},online ? "一起返回房间" : "重新远航",online ? "again" : "solo",true);
    }
    if (history || rules) overlay(c);
    if (!notice.empty()) {
        c.fill({309,653,662,53},0x582f33);
        c.text({309,653,662,53},notice,19,paper,true);
    }
}
} // namespace fog
