#include "Game.h"
#include <algorithm>
#include <cmath>

namespace fog {
namespace {
constexpr Color night = 0x091928, deep = 0x102536, cream = 0xffedbc;
Color blend(Color a, Color b, int t) {
    Color out = 0;
    for (int shift : {0, 8, 16}) {
        unsigned x = (a >> shift) & 255, y = (b >> shift) & 255;
        out |= ((x * (100 - t) + y * t) / 100) << shift;
    }
    return out;
}

struct Brush {
    Canvas& c;
    float x, y, s;
    Brush(Canvas& canvas, int a, int b, float scale) : c(canvas), x(a), y(b), s(scale) {}
    Point pt(float a, float b) { return {x + a * s, y + b * s}; }
    void oval(int a, int b, int w, int h, Color color) {
        c.ellipse(x + a*s, y + b*s, w*s, h*s, color);
    }
    void stroke(int a, int b, int d, int e, float w, Color color) {
        c.line(pt(a,b), pt(d,e), w*s, color);
    }
    void shape(Color color, std::initializer_list<int> coords) {
        vector<Point> points;
        auto it = coords.begin();
        while (it != coords.end()) {
            int a = *it++;
            int b = *it++;
            points.push_back(pt(a,b));
        }
        c.polygon(points, color);
    }
};
void star(Brush& b, int x, int y, int r, Color color) {
    b.shape(color,{x,y-r,x+2,y,x,y+r,x-2,y});
    b.shape(color,{x-r,y,x,y-2,x+r,y,x,y+2});
}
} // namespace

void coast(Canvas& c, bool menu) {
    int horizon = menu ? 481 : 302;
    for (int y=0; y<horizon; y+=3)
        c.fill({0,y,1280,3},blend(0x081527,0x486d79,100*y/horizon));
    Brush b(c,0,0,1);
    for (int i=0; i<95; ++i) {
        int x = (i*347 + i*i*11) % 1277;
        int y = (i*123 + i*i*31) % (horizon-45);
        if (i%11 == 0) star(b,x,y,5,0xddeada);
        else b.oval(x,y,1,1,0x8eb4bb);
    }
    int mx = menu ? 910 : 638, my = menu ? 220 : 159, r = menu ? 144 : 64;
    for (int i=6; i>0; --i)
        b.oval(mx,my,r+i*9,r+i*9,blend(0x94c4bc,0x29475a,60+i*6));
    b.oval(mx,my,r,r,0xffedc0);
    b.oval(mx-r/4,my-r/4,r/2,r/2,0xfff0c7);
    for (int i=0; i<7; ++i) {
        int x=mx-210+((i*103)%370), y=my+25+i*13;
        b.stroke(x,y,x+55+(i%3)*39,y,2,0xc5d5c0);
    }
    for (int i=0; i<5; ++i) {
        int x = mx-205+i*28, y = my-57+((i*17)%48);
        b.stroke(x-7,y-3,x,y,2,deep);
        b.stroke(x,y,x+6,y-6,2,deep);
    }
    for (int layer=0; layer<3; ++layer) {
        Color rock[] = {0x345466,0x233f52,0x162f44};
        for (int i=0; i<14; ++i) {
            int x=i*106-90+layer*29;
            int height=(i*77+layer*41)%103+25;
            if (std::abs(x-mx)<160) height/=3;
            b.shape(rock[layer],{x-102,horizon,x,horizon-height+layer*7,x+130,horizon});
        }
    }
    for (int y=horizon; y<720; y+=3)
        c.fill({0,y,1280,3},blend(0x296172,night,std::min(100,(y-horizon)*100/210)));
    for (int i=0;i<155;++i) {
        int x=(i*397)%1270, y=horizon+(i*71)%188;
        b.stroke(x,y,x+10+i%40,y,1,0x427888);
    }
    for (int i=0;i<52;++i) {
        int x=mx+(i*47)%137-68, y=horizon+3+(i*17)%145;
        b.stroke(x,y,x+12+i%37,y,2,i%3 ? 0xd7c294 : 0x789697);
    }
    if (!menu) return;
    Brush tower(c,955,481,1);
    tower.shape(0x16293c,{-200,12,-87,-39,10,-51,116,-13,185,13});
    tower.shape(0x0e2132,{-110,-5,-7,-47,91,16,-183,23});
    tower.shape(0x142738,{-43,-29,-21,-221,22,-221,48,-22});
    tower.shape(0x375164,{-43,-29,-21,-221,-5,-221,-12,-38});
    tower.shape(0x0b1e30,{-37,-219,-40,-230,40,-230,37,-219});
    tower.shape(0x17283a,{-27,-230,-27,-276,27,-276,27,-230});
    tower.shape(0x0c2031,{-41,-276,0,-309,41,-276});
    tower.stroke(0,-305,0,-332,4,deep);
    tower.shape(0xffda82,{-20,-236,-20,-269,19,-269,19,-236});
    tower.shape(0xffe8a4,{-20,-265,-326,-216,-337,-192,-20,-245});
    for (int x : {-8,8}) tower.stroke(x,-270,x,-236,3,deep);
    for (int y : {-179,-126,-74}) tower.oval(-8,y,4,9,0xf0b167);
    for (int i=0;i<12;++i) {
        int x=716+(i*87)%554;
        int y=605+(i*47)%113;
        b.shape(0x091a29,{x-120,720,x-13,y,x+46,y+11,x+150,720});
    }
    b.shape(0x0c1c2d,{0,0,460,0,570,720,0,720});
    b.shape(0x12283a,{458,0,467,0,577,720,568,720});
    b.stroke(467,0,577,720,2,0xab9567);
    keeper(c,790,643,1.27f);
}

void keeper(Canvas& c,int x,int y,float scale,bool second) {
    Brush b(c,x,y,scale);
    Color cloak = second ? 0x7a4d83 : 0x167378;
    Color trim = second ? 0xc685ad : 0x45b8ae;
    b.oval(0,0,76,10,0x0c1c2c);
    for(int foot : {-18,16}) b.oval(foot,-11,13,12,night);
    b.shape(night,{-13,-104,-74,-19,-21,-11,9,-14,48,-20,27,-99});
    b.shape(cloak,{-18,-105,-68,-28,-11,-20,37,-32,20,-93});
    b.shape(trim,{-20,-97,-67,-28,-37,-35,6,-90});
    b.shape(0x164151,{-9,-87,-23,-21,14,-32,18,-87});
    b.stroke(28,-80,58,-61,13,night);
    b.stroke(58,-60,63,-107,4,0xc88c48);
    b.stroke(63,-107,91,-107,4,0xc88c48);
    b.stroke(89,-107,89,-93,2,cream);
    b.oval(89,-72,21,23,0xbf7837);
    b.oval(89,-72,13,19,0xffcd64);
    b.oval(89,-72,6,15,0xfff2c4);
    for(int a : {-94,-51}) b.stroke(74,a,104,a,5,night);
    b.shape(night,{-53,-106,-39,-157,0,-184,40,-150,48,-102,4,-75});
    b.shape(cloak,{-48,-112,-31,-156,0,-178,33,-150,41,-116,0,-85});
    b.shape(trim,{-48,-112,-31,-156,0,-178,15,-160,-26,-119});
    b.oval(9,-120,34,31,0x071827);
    b.oval(16,-117,25,23,0xffe9b8);
    b.shape(0xffe9b8,{-9,-119,16,-85,41,-119});
    for(int a : {10,30}) b.oval(a,-117,3,7,night);
    b.stroke(-32,-95,23,-87,10,0xe98b47);
    b.shape(0xffb85e,{-24,-98,-84,-107,-69,-90,-30,-82});
    b.shape(0xe78b48,{-71,-106,-110,-87,-78,-91});
    star(b,86,-130,7,cream);
    star(b,107,-100,5,cream);
}

void creature(Canvas& c,int kind,int x,int y,float scale) {
    Brush b(c,x,y,scale);
    b.oval(0,0,112,12,night);
    if (kind==0) {
        for(int side : {-1,1}) {
            for (int i=0;i<3;++i) {
                int a=side*(64+i*20);
                b.stroke(side*38,-45,a,-34-i*10,10,0xcf6040);
                b.stroke(a,-34-i*10,a+side*15,-6,7,0xfa9954);
            }
            b.stroke(side*48,-63,side*97,-98,15,0x8b4140);
            b.oval(side*100,-106,28,28,0xe47a43);
            b.shape(0xffb95d,{side*77,-114,side*79,-156,side*101,-116});
            b.shape(0xffb95d,{side*100,-119,side*129,-150,side*126,-102});
        }
        b.oval(0,-68,74,48,0xa04138);
        b.oval(0,-81,67,37,0xe97543);
        b.stroke(-32,-61,32,-61,17,night);
        for(int a:{-20,20}) b.oval(a,-62,5,7,cream);
    } else if(kind==1) {
        b.stroke(0,-82,75,-22,7,0x5ed4d8);
        b.stroke(75,-22,134,-60,4,0x5ed4d8);
        for(int side : {-1,1}) {
            b.shape(0x39b7bf,{0,-145,side*147,-182,side*87,-88,0,-60});
            b.shape(0x326492,{0,-129,side*125,-165,side*70,-73,0,-52});
            b.stroke(side*24,-100,side*99,-141,5,0x83ebd0);
        }
        b.oval(0,-98,44,54,0x162943);
        b.shape(0xd2f3d8,{-29,-116,0,-138,29,-116,0,-58});
        for(int a:{-12,12}) b.oval(a,-109,4,7,night);
    } else {
        for(int side : {-1,1}) {
            for(int i=0;i<3;++i) {
                int a=side*(29+i*20), h=-21-i*13;
                b.stroke(a,-92,a+side*8,h,16,0x433953);
                b.stroke(a+side*8,h,a+side*36,h+10,14,0x86618c);
                b.stroke(a+side*36,h+10,a+side*49,h-14,8,0xcc8296);
            }
            b.shape(0xc08069,{side*49,-129,side*94,-198,side*82,-126,side*60,-100});
        }
        b.oval(0,-122,73,76,0x312c49);
        b.oval(0,-129,64,64,0x67486d);
        b.shape(0x382e51,{-52,-146,0,-194,52,-146,76,-78,-76,-78});
        b.stroke(-83,-78,83,-78,12,0xd89658);
        b.stroke(-75,-85,75,-85,3,cream);
        b.shape(0xffc77a,{-48,-129,0,-153,48,-129,0,-105});
        b.oval(0,-129,15,22,0xb84242);
        b.oval(0,-129,5,19,night);
        b.oval(-5,-138,4,5,cream);
        b.shape(0xe8a75e,{-31,-180,-46,-221,-12,-199,0,-235,13,-199,46,-221,31,-180});
        b.oval(0,-199,6,10,0xfff2a8);
    }
}

void emblem(Canvas& c,int kind,int x,int y,float scale) {
    Brush b(c,x,y,scale);
    const auto& card = cards[kind];
    Color tone=card.poison ? 0x80dfaf : card.guard ? 0x7bcbe2 : 0xffb367;
    b.oval(0,0,33,33,0x102333);
    b.oval(0,0,29,29,0x1d3948);
    if (card.poison) {
        b.shape(tone,{0,-25,15,0,0,20,-15,0});
        b.oval(0,5,15,14,tone);
        b.oval(-5,4,4,6,cream);
        for (int i=0;i<3;++i) b.oval(15+4*i,-10+6*i,2,2,tone);
    } else if(card.guard) {
        b.shape(tone,{-18,-14,0,-22,18,-14,15,7,0,23,-15,7});
        b.shape(0x235572,{-13,-10,0,-16,13,-10,10,5,0,16,-10,5});
        star(b,0,0,10,cream);
    } else {
        b.shape(tone,{-16,10,24,-23,-7,16});
        b.stroke(-20,20,-9,9,5,cream);
        b.stroke(-20,4,-4,20,4,tone);
        star(b,-12,-12,8,cream);
    }
    if (kind==Bloom || kind==Storm || kind==Reef) star(b,22,-22,8,cream);
}
} // namespace fog
