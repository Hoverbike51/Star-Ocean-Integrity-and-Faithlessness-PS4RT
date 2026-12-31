// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>
#include <commctrl.h>
#include <richedit.h>
#include <uxtheme.h>
#include <algorithm>
#include <string>
#include <cwchar>
#include <string_view>
#include <vector>

namespace So5Log {
// Retain only evicted renderer diagnostics. Repetitive guest-service output must
// not erase the first refusal before the user can export it. No per-line disk IO.
struct RetainedDiagnostics {
    static constexpr size_t Capacity=256, Initial=64;
    std::vector<std::wstring> lines;
    void Keep(const std::wstring& line) {
        constexpr std::wstring_view markers[]={L"Upscaler:",L"Scene preset",L"Scene resolution:",
            L"Screen mask:",L"Scene pass:",L"Output resolution:",L"PS4RT: FSR",L"PS4RT: DLSS",L"PS4RT: scene camera",L"Camera motion:",L"Ultrawide:",L"GPU: using",L"Runtime: thread affinity mode:"};
        if(std::none_of(std::begin(markers),std::end(markers),[&](auto marker){return line.find(marker)!=std::wstring::npos;})) return;
        if(lines.size()==Capacity) lines.erase(lines.begin()+Initial);
        lines.push_back(line);
    }
    void Clear() { lines.clear(); }
};
// Stamp completed records once at ingestion. Display, selection and export reuse
// the stored record, so repainting or receiving another pipe chunk never changes its time.
// UE4SS-style local wall-clock time. Fractional digits come from the Windows
// precise clock (100 ns units); they do not imply 100 ns clock accuracy.
inline std::wstring Stamp(std::wstring_view line, const SYSTEMTIME& time, unsigned fraction) {
    wchar_t prefix[40]{};
    std::swprintf(prefix, std::size(prefix), L"[%04u-%02u-%02u %02u:%02u:%02u.%07u] ",
                  unsigned(time.wYear), unsigned(time.wMonth), unsigned(time.wDay),
                  unsigned(time.wHour), unsigned(time.wMinute), unsigned(time.wSecond), fraction);
    std::wstring result(prefix);
    result.append(line);
    return result;
}
inline std::wstring Stamp(std::wstring_view line, const SYSTEMTIME& time) {
    return Stamp(line,time,unsigned(time.wMilliseconds)*10000);
}
inline std::wstring Stamp(std::wstring_view line) {
    FILETIME utc{},local{};SYSTEMTIME time{};
    GetSystemTimePreciseAsFileTime(&utc);
    if(!FileTimeToLocalFileTime(&utc,&local) || !FileTimeToSystemTime(&local,&time)) {
        GetLocalTime(&time);return Stamp(line,time);
    }
    ULARGE_INTEGER ticks{};ticks.LowPart=utc.dwLowDateTime;ticks.HighPart=utc.dwHighDateTime;
    return Stamp(line,time,unsigned(ticks.QuadPart%10000000));
}
}

// Native read-only console: selection, Unicode copying and scrolling are provided
// by Windows Rich Edit. No clipboard data is read by the launcher.
class LogConsole {
    HWND window{};HFONT font{};int font_pixels=16;RECT placed{};std::vector<std::wstring> displayed;
    static void ApplyColors(HWND w) {
        SendMessageW(w,EM_SETBKGNDCOLOR,0,RGB(2,10,16));
        CHARFORMAT2W cf{};cf.cbSize=sizeof(cf);cf.dwMask=CFM_COLOR;
        cf.crTextColor=RGB(158,204,193); // Explicit color: never CFE_AUTOCOLOR.
        SendMessageW(w,EM_SETCHARFORMAT,SCF_DEFAULT,reinterpret_cast<LPARAM>(&cf));
        SendMessageW(w,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&cf));
    }
    static LRESULT CALLBACK Events(HWND w,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
        if(msg==WM_KEYDOWN && (GetKeyState(VK_CONTROL)&0x8000)) {
            if(wp=='A') {SendMessageW(w,EM_SETSEL,0,-1);return 0;}
            if(wp=='C') {SendMessageW(w,WM_COPY,0,0);return 0;}
        }
        if(msg==WM_THEMECHANGED || msg==WM_SYSCOLORCHANGE) {
            const auto result=DefSubclassProc(w,msg,wp,lp);ApplyColors(w);return result;
        }
        if(msg==WM_NCDESTROY) RemoveWindowSubclass(w,Events,1);
        return DefSubclassProc(w,msg,wp,lp);
    }
public:
    ~LogConsole() {if(IsWindow(window)) DestroyWindow(window);if(font) DeleteObject(font);}
    HWND Handle() const {return window;}
    bool Create(HWND parent) {
        static const HMODULE rich=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!rich) return false;
        window=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|WS_TABSTOP|WS_VSCROLL|WS_HSCROLL|
            ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|ES_AUTOHSCROLL,0,0,1,1,parent,nullptr,
            reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(parent,GWLP_HINSTANCE)),nullptr);
        if(!window) return false;
        SetWindowSubclass(window,Events,1,0);
        SetWindowTheme(window,L"DarkMode_Explorer",nullptr);
        SendMessageW(window,EM_SETBKGNDCOLOR,0,RGB(2,10,16));
        font=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Consolas");
        SendMessageW(window,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
        ApplyColors(window);
        SendMessageW(window,EM_EXLIMITTEXT,0,16*1024*1024);
        // A target width of one disables word wrapping. Long diagnostics use the
        // horizontal scrollbar rather than being cut into narrow visual lines.
        SendMessageW(window,EM_SETTARGETDEVICE,0,1);
        SendMessageW(window,EM_SETUNDOLIMIT,0,0);
        return true;
    }
    void SetScale(float scale) {
        const int pixels=std::clamp(int(16*scale+.5f),16,24);
        if(!window||pixels==font_pixels)return;
        HFONT next=CreateFontW(-pixels,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Consolas");
        if(!next)return;
        SendMessageW(window,WM_SETFONT,reinterpret_cast<WPARAM>(next),FALSE);
        ApplyColors(window);
        if(font)DeleteObject(font);font=next;font_pixels=pixels;
    }
    void Show(bool show) {if(window && bool(GetWindowLongPtrW(window,GWL_STYLE)&WS_VISIBLE)!=show) ShowWindow(window,show?SW_SHOWNA:SW_HIDE);}
    void Place(int x,int y,int width,int height) {
        if(placed.left!=x || placed.top!=y || placed.right!=width || placed.bottom!=height) {
            SetWindowPos(window,nullptr,x,y,std::max(1,width),std::max(1,height),SWP_NOZORDER|SWP_NOACTIVATE);
            placed=RECT{x,y,width,height};
        }
    }
    void Update(const std::vector<std::wstring>& lines) {
        if(!window || lines==displayed) return;
        CHARRANGE selection{};SendMessageW(window,EM_EXGETSEL,0,reinterpret_cast<LPARAM>(&selection));
        POINT scroll{};SendMessageW(window,EM_GETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll));
        SCROLLINFO bar{sizeof(bar),SIF_ALL};GetScrollInfo(window,SB_VERT,&bar);
        const bool follow=selection.cpMin==selection.cpMax && bar.nPos>=bar.nMax-int(bar.nPage)+1;
        const bool append=lines.size()>=displayed.size() && std::equal(displayed.begin(),displayed.end(),lines.begin());
        size_t removed=0;
        if(!append && !lines.empty()) for(size_t start=1;start<displayed.size();++start) {
            const size_t overlap=std::min(displayed.size()-start,lines.size());
            if(std::equal(displayed.begin()+start,displayed.begin()+start+overlap,lines.begin())) {removed=start;break;}
        }
        if(removed) {
            LONG chars=0;for(size_t i=0;i<removed;++i) chars+=LONG(displayed[i].size()+1);
            selection.cpMin=std::max<LONG>(0,selection.cpMin-chars);selection.cpMax=std::max<LONG>(0,selection.cpMax-chars);
        }
        const LONG first_line=LONG(SendMessageW(window,EM_GETFIRSTVISIBLELINE,0,0));
        std::wstring text;
        for(size_t i=append?displayed.size():0;i<lines.size();++i) {
            if(i || (!append && !text.empty())) text+=L'\r';
            text+=lines[i];
        }
        SendMessageW(window,WM_SETREDRAW,FALSE,0);
        if(append) {SendMessageW(window,EM_SETSEL,-1,-1);SendMessageW(window,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(text.c_str()));}
        else SetWindowTextW(window,text.c_str());
        ApplyColors(window);
        if(follow) {SendMessageW(window,EM_SETSEL,-1,-1);SendMessageW(window,EM_SCROLLCARET,0,0);}
        else {
            SendMessageW(window,EM_EXSETSEL,0,reinterpret_cast<LPARAM>(&selection));
            SendMessageW(window,EM_SETSCROLLPOS,0,reinterpret_cast<LPARAM>(&scroll));
            if(removed) SendMessageW(window,EM_LINESCROLL,0,std::max<LONG>(0,first_line-LONG(removed))-LONG(SendMessageW(window,EM_GETFIRSTVISIBLELINE,0,0)));
        }
        SendMessageW(window,WM_SETREDRAW,TRUE,0);InvalidateRect(window,nullptr,FALSE);
        displayed=lines;
    }
};
