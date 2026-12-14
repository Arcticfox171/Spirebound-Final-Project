#include "WindowsCanvas.h"
#include <windowsx.h>
#include <iphlpapi.h>
#include <memory>

namespace {
using namespace fog;
const wchar_t className[] = L"FogLanternPlaytest";
int openWindows = 0;
constexpr UINT openPairMessage = WM_APP+1;

string localAddresses() {
    ULONG bytes = 16000;
    vector<unsigned char> data(bytes);
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    auto list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
    ULONG status = GetAdaptersAddresses(AF_INET,flags,nullptr,list,&bytes);
    if (status == ERROR_BUFFER_OVERFLOW) {
        data.resize(bytes);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
        status = GetAdaptersAddresses(AF_INET,flags,nullptr,list,&bytes);
    }
    string result;
    if (status == NO_ERROR) {
        for (auto adapter=list; adapter; adapter=adapter->Next) {
            if (adapter->OperStatus!=IfOperStatusUp || !adapter->FirstUnicastAddress ||
                (adapter->IfType!=IF_TYPE_IEEE80211 && adapter->IfType!=IF_TYPE_ETHERNET_CSMACD)) continue;
            auto address = reinterpret_cast<sockaddr_in*>(adapter->FirstUnicastAddress->Address.lpSockaddr);
            char ip[INET_ADDRSTRLEN];
            if (!inet_ntop(AF_INET,&address->sin_addr,ip,sizeof(ip))) continue;
            if (!result.empty()) result += "   /   ";
            result += ip;
            if (result.size()>33) break;
        }
    }
    return result.empty() ? "请用 ipconfig 查看 IPv4" : result;
}

struct Window {
    Game game;
    Gdiplus::Bitmap image{1280,720,PixelFormat32bppPARGB};
    Rect area{0,0,1280,720};
    std::unique_ptr<Gdiplus::Bitmap> frame;

    void present(HDC dc, int width, int height) {
        if (width <= 0 || height <= 0) return;
        // Keep the scaled scene and its margins together. Never clear the live
        // window between hover states, even when scaling takes several frames.
        bool resized = !frame || frame->GetWidth() != static_cast<UINT>(width) ||
                       frame->GetHeight() != static_cast<UINT>(height);
        if (resized) {
            frame = std::make_unique<Gdiplus::Bitmap>(width,height,PixelFormat32bppRGB);
        }
        if (game.dirty || resized) {
            if (game.dirty) {
                WindowsCanvas canvas(image);
                game.draw(canvas);
            }
            Gdiplus::Graphics surface(frame.get());
            surface.Clear(Gdiplus::Color(7,19,29));
            surface.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            surface.DrawImage(&image,area.x,area.y,area.w,area.h);
        }
        Gdiplus::Graphics display(dc);
        display.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        display.DrawImage(frame.get(),0,0,width,height);
    }

    void paint(HWND hwnd) {
        PAINTSTRUCT info{};
        HDC dc = BeginPaint(hwnd,&info);
        RECT client{};
        GetClientRect(hwnd,&client);
        present(dc,client.right,client.bottom);
        EndPaint(hwnd,&info);
    }
};

HWND createWindow(Window* data, int x, int y, int width, int height, const wchar_t* title) {
    return CreateWindowExW(0,className,title,WS_OVERLAPPEDWINDOW,
        x,y,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),data);
}

void pairWindows(HWND first, Window& room) {
    if (!room.game.host(0)) return;
    auto second = std::make_unique<Window>();
    second->game.join("127.0.0.1",room.game.port());
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int w=(work.right-work.left)/2, h=std::min<int>(work.bottom-work.top,w*9/16+38);
    int y=(work.top+work.bottom-h)/2;
    HWND guest = createWindow(second.get(),work.left+w,y,w,h,L"雾海引灯  ·  窗口 2");
    if (!guest) {
        room.game.dispatch("menu");
        return;
    }
    second.release();
    ShowWindow(first,SW_RESTORE);
    SetWindowPos(first,nullptr,work.left,y,w,h,SWP_NOZORDER);
    ShowWindow(guest,SW_SHOW);
}

LRESULT CALLBACK handler(HWND hwnd,UINT msg,WPARAM key,LPARAM param) {
    auto win = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        auto setup = reinterpret_cast<CREATESTRUCTW*>(param);
        win = static_cast<Window*>(setup->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(win));
    }
    if (!win) return DefWindowProcW(hwnd,msg,key,param);
    auto& game = win->game;
    switch(msg) {
    case WM_CREATE:
        ++openWindows;
        game.openPair = [hwnd] { PostMessageW(hwnd,openPairMessage,0,0); };
        game.addresses = localAddresses();
        SetTimer(hwnd,1,16,nullptr);
        return 0;
    case openPairMessage:
        if (game.page()==Page::Menu) pairWindows(hwnd,*win);
        return 0;
    case WM_TIMER:
        game.tick();
        if (game.dirty) InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    case WM_SIZE: {
        int w=LOWORD(param),h=HIWORD(param);
        if (w && h) {
            int width=std::min(w,h*16/9),height=std::min(h,w*9/16);
            win->area={(w-width)/2,(h-height)/2,width,height};
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    }
    case WM_PAINT: win->paint(hwnd); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_CHAR:
        if (key<128) game.key(static_cast<char>(key));
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP: {
        const auto& area=win->area;
        if (!area.w || !area.h) return 0;
        int x=(GET_X_LPARAM(param)-area.x)*1280/area.w;
        int y=(GET_Y_LPARAM(param)-area.y)*720/area.h;
        if (msg==WM_MOUSEMOVE) game.move(x,y);
        else game.click(x,y);
        if (game.dirty) InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd,1);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
        delete win;
        if (--openWindows==0) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd,msg,key,param);
}
} // namespace

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
    SetProcessDPIAware();
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput options;
    if (Gdiplus::GdiplusStartup(&token,&options,nullptr)!=Gdiplus::Ok) return 1;
    WNDCLASSW cls{};
    cls.lpfnWndProc=handler;
    cls.hInstance=instance;
    cls.lpszClassName=className;
    cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    RegisterClassW(&cls);
    RECT desktop{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&desktop,0);
    int width=std::min<int>(1296,desktop.right-desktop.left);
    int height=std::min<int>(759,desktop.bottom-desktop.top);
    auto data=std::make_unique<Window>();
    HWND mainWindow=createWindow(data.get(),(desktop.left+desktop.right-width)/2,
                                 (desktop.top+desktop.bottom-height)/2,width,height,L"雾海引灯");
    if (!mainWindow) return 1;
    data.release();
    ShowWindow(mainWindow,show);
    MSG message{};
    while (GetMessageW(&message,nullptr,0,0)>0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
