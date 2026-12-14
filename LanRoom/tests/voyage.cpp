#include "Game.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace fog;
using namespace std::chrono;

namespace {
void check(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// Exercise the normal click handlers using the same 1280 x 720 layout as the app.
struct TestScreen : Canvas {
    void fill(Rect,Color) override {}
    void ellipse(float,float,float,float,Color) override {}
    void line(Point,Point,float,Color) override {}
    void polygon(const vector<Point>&,Color) override {}
    void text(Rect,const string&,int,Color,bool,bool) override {}
};

void click(Game& game,int x,int y) {
    TestScreen screen;
    game.draw(screen);
    game.move(x,y);
    game.click(x,y);
}

int best(const View& view) {
    int index = -1, high = -1;
    for (int i=0;i<static_cast<int>(view.hand.size());++i) {
        const Card& card = cards[view.hand[i].kind];
        if (card.cost > view.party[view.active].energy) continue;
        int score = card.poison*6 + card.damage + card.guard/3;
        if (card.cost == 0) score += 10;
        if (score > high) { high = score; index = i; }
    }
    return index;
}

void clickTurn(Game& game, bool pass=false) {
    int index = pass ? -1 : best(game.snapshot());
    if (index < 0) click(game,1111,610);
    else click(game,95+194*index,531);
}

void adventure(int branch,int prize) {
    Game game(33 + branch);
    click(game,225,344);
    check(game.page()==Page::Routes,"missing routes");
    click(game,320+552*branch,515);
    check(game.snapshot().enemy==branch,"wrong route");
    for(int i=0;i<100 && game.page()==Page::Fight;++i) clickTurn(game);
    check(game.page()==Page::Reward,"first fight");
    int hp = game.snapshot().party[0].hp;
    click(game,360+244*prize,380);
    const auto& next = game.snapshot();
    check(game.page()==Page::Fight && next.enemy==2,"boss not started");
    check(next.hand.front().kind==Bloom+prize && next.party[0].draw==6,"reward not added");
    check(next.party[0].hp==std::min(42,hp+8),"HP carry");
    for(int i=0;i<100 && game.page()==Page::Fight;++i) clickTurn(game);
    check(game.page()==Page::Result && game.snapshot().won(),"boss victory");
    click(game,591,510);
    check(game.page()==Page::Routes,"restart");
}

void rules() {
    Voyage engine(12);
    std::array<lan::Player,2> players;
    for(auto& p : players) p.character="keeper";
    check(engine.start(players).empty(),"start failure");
    const auto a = lan::Seat::Host, b = lan::Seat::Guest;
    auto before = engine.viewFor(a);
    check(engine.act(b,"end")=="not_your_turn","wrong turn");
    check(engine.act(a,"play 201 enemy")=="not_your_card","ownership");
    check(engine.act(a,"play 1000 enemy")=="not_your_card","missing card");
    check(engine.viewFor(a)==before,"illegal command mutated state");
    View view;
    check(View::decode(before,view),"round trip");
    check(!View::decode("2 1 1 400",view),"malformed snapshot");
    check(view.party[0].shield==5 && view.party[1].shield==5,"opening relic");
    bool poison=false, damage=false, low=false;
    for(unsigned seed=1;seed<=100;++seed) {
        Voyage test(seed);
        test.start(players);
        auto initial = test.view(0);
        for(const auto& copy : initial.hand) {
            const auto& card = cards[copy.kind];
            const auto command = "play "+to_string(copy.id);
            bool attacks = card.damage || card.poison;
            auto oldView=test.view(0);
            auto saved=test.viewFor(a);
            check(test.act(a,command+(attacks ? " self":" enemy"))=="bad_target","target");
            check(test.viewFor(a)==saved,"rejected target mutated snapshot");
            auto error=test.act(a,command+(attacks ? " enemy":" self"));
            if (error=="low_energy") {
                low=true;
                check(test.viewFor(a)==saved,"low energy changed state");
            } else {
                check(error.empty(),"legal card rejected");
                auto after=test.view(0);
                if (card.poison) {
                    check(after.poison==oldView.poison+card.poison+1,"poison relic");
                    poison=true;
                }
                if (oldView.poison && card.damage) {
                    check(after.hp==oldView.hp-card.damage-2,"class ability");
                    damage=true;
                }
            }
        }
    }
    check(poison && damage && low,"coverage");
    engine.act(a,"end");
    check(engine.view(0).party[0].shield==11,"leftover energy");
    engine.act(b,"end");
    check(engine.view(0).party[0].hp==42 && engine.view(0).party[0].shield==0,"block clear");
    engine.act(a,"end");
    engine.act(b,"end");
    check(engine.view(0).hand.size()==5 && engine.view(0).party[0].draw==5,"reshuffle");
}

void sync(Game& host,Game& guest,int ms=55) {
    auto until=steady_clock::now()+milliseconds(ms);
    do {
        host.tick();
        guest.tick();
        std::this_thread::sleep_for(milliseconds(1));
    } while (steady_clock::now()<until);
}

void coop() {
    Game host(14), guest(36);
    check(host.host(0),"listen");
    guest.join("127.0.0.1",host.port());
    sync(host,guest,200);
    for (int run=0;run<3;++run) {
        click(host,450,553);
        click(guest,450,553);
        sync(host,guest,160);
        click(host,818,558);
        sync(host,guest,130);
        check(host.page()==Page::Fight && guest.page()==Page::Fight,"start");
        if (run==2) {
            click(guest,1170,30);
            sync(host,guest);
            check(host.page()==Page::Room && guest.page()==Page::Menu,"leave mid battle");
            return;
        }
        for(int step=0;step<120 && host.page()==Page::Fight;++step) {
            auto a=host.snapshot(), b=guest.snapshot();
            for (auto c : a.hand) check(c.id<200,"leaked guest card");
            for (auto c : b.hand) check(c.id>=200,"leaked host card");
            a.hand.clear();
            b.hand.clear();
            check(a.encode()==b.encode(),"public status mismatch");
            auto& actor=a.active==0 ? host : guest;
            clickTurn(actor,run==1);
            sync(host,guest,70);
        }
        check(host.page()==Page::Result && guest.page()==Page::Result,"settlement");
        check(host.snapshot().won()==(run==0) && guest.snapshot().won()==(run==0),"wrong outcome");
        click(host,625,506);
        sync(host,guest,100);
        check(host.page()==Page::Room && guest.page()==Page::Room,"rematch");
    }
}
} // namespace

int main() {
    try {
        rules();
        std::cout << "PASS 100 deck seeds, validation, relics, private state and shuffle\n";
        for (int branch=0;branch<2;++branch)
            for (int reward=0;reward<3;++reward) adventure(branch,reward);
        std::cout << "PASS two routes x three rewards, boss victories, restart\n";
        coop();
        std::cout << "PASS TCP shared/public and private views, win, loss, rematch, disconnect\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
}
