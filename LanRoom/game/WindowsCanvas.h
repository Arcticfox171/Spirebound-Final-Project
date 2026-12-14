#pragma once
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <gdiplus.h>
#include "Game.h"

namespace fog {
class WindowsCanvas final : public Canvas {
    Gdiplus::Graphics gfx;
    Gdiplus::FontFamily font{L"Microsoft YaHei"};
    static Gdiplus::Color rgb(Color color) { return Gdiplus::Color(0xff000000u | color); }
public:
    explicit WindowsCanvas(Gdiplus::Bitmap& target) : gfx(&target) {
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    }
    void fill(Rect box,Color color) override {
        Gdiplus::SolidBrush brush(rgb(color));
        gfx.FillRectangle(&brush,box.x,box.y,box.w,box.h);
    }
    void ellipse(float x,float y,float rx,float ry,Color color) override {
        Gdiplus::SolidBrush brush(rgb(color));
        gfx.FillEllipse(&brush,x-rx,y-ry,2*rx,2*ry);
    }
    void line(Point a,Point b,float width,Color color) override {
        Gdiplus::Pen pen(rgb(color),width);
        pen.SetLineCap(Gdiplus::LineCapRound,Gdiplus::LineCapRound,Gdiplus::DashCapRound);
        gfx.DrawLine(&pen,a.x,a.y,b.x,b.y);
    }
    void polygon(const vector<Point>& points,Color color) override {
        vector<Gdiplus::PointF> vertices;
        for (auto p : points) vertices.emplace_back(p.x,p.y);
        Gdiplus::SolidBrush brush(rgb(color));
        gfx.FillPolygon(&brush,vertices.data(),static_cast<int>(vertices.size()));
    }
    void text(Rect box,const string& value,int size,Color color,bool center,bool bold) override {
        if (value.empty()) return;
        std::wstring wide(value.size(),0);
        int n = MultiByteToWideChar(CP_UTF8,0,value.data(),static_cast<int>(value.size()),
                                    &wide[0],static_cast<int>(wide.size()));
        Gdiplus::SolidBrush brush(rgb(color));
        Gdiplus::StringFormat format;
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        format.SetAlignment(center ? Gdiplus::StringAlignmentCenter : Gdiplus::StringAlignmentNear);
        format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::RectF area(box.x,box.y,box.w,box.h);
        Gdiplus::Font face(&font,static_cast<float>(size),bold ? Gdiplus::FontStyleBold : 0,Gdiplus::UnitPixel);
        gfx.DrawString(wide.data(),n,&face,area,&format,&brush);
    }
};
} // namespace fog
