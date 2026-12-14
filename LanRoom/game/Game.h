#pragma once
#include "Voyage.h"
#include <chrono>
#include <functional>

namespace fog {
using Color = unsigned;
struct Point { float x, y; };
struct Rect {
    int x, y, w, h;
    bool contains(int a, int b) const {
        return x <= a && a < x + w && y <= b && b < y + h;
    }
};

struct Canvas {
    virtual ~Canvas() = default;
    virtual void fill(Rect box, Color color) = 0;
    virtual void ellipse(float x, float y, float rx, float ry, Color color) = 0;
    virtual void line(Point from, Point to, float width, Color color) = 0;
    virtual void polygon(const vector<Point>& points, Color color) = 0;
    virtual void text(Rect box, const string& value, int size, Color color,
                      bool centered = false, bool bold = false) = 0;
};

void coast(Canvas& c, bool menu);
void keeper(Canvas& c, int x, int y, float scale, bool second = false);
void creature(Canvas& c, int kind, int x, int y, float scale);
void emblem(Canvas& c, int kind, int x, int y, float scale);

enum class Page { Menu, Routes, Join, Room, Fight, Reward, Result };
struct Button { Rect box; string action; };

class Game {
public:
    explicit Game(unsigned seed = std::random_device{}()) : engine(seed) {}
    bool host(unsigned short port = 39527);
    void join(const string& address, unsigned short port = 39527);
    unsigned short port() const { return room.port(); }
    void tick();
    void draw(Canvas& canvas);
    void click(int x, int y);
    void move(int x, int y);
    void key(char ch);
    void dispatch(const string& command);
    Page page() const { return current; }
    const View& snapshot() const { return view; }
    bool dirty = true;
    std::function<void()> openPair;
    string addresses;

private:
    Voyage engine;
    lan::Session room{settings()};
    lan::Phase phase = lan::Phase::Offline;
    std::uint64_t revision = 0;
    View view;
    Page current = Page::Menu;
    bool online = false, history = false, rules = false, localPair = false;
    int me = 0, logOffset = 0;
    string ip, notice, hover;
    std::chrono::steady_clock::time_point until;
    vector<Button> buttons;
    void go(Page next);
    void warn(const string& error);
    void play(const string& command);
    void button(Canvas& c, Rect box, const string& label, const string& action,
                bool primary = false, bool enabled = true);
    void fight(Canvas& c);
    void drawRoom(Canvas& c);
    void card(Canvas& c, int x, int y, int kind, const string& action, bool enabled);
    void overlay(Canvas& c);
    string at(int x, int y) const;
};
} // namespace fog
