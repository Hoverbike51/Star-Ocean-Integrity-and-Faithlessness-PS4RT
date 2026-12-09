/* Minimal Essentiel fallback: Windows-only imports, usable when application DLLs
 * are missing. System error text remains localized by Windows. */
#include <wchar.h>

static const WCHAR *bootstrap_error_text;
static const WCHAR bootstrap_popup_class[]=L"SO5.Essentiel.StartupError";

static void bootstrap_text(HDC dc,const WCHAR *text,RECT area,int size,int weight,COLORREF color,UINT flags) {
    HFONT font=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    HGDIOBJ previous=SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,text,-1,&area,flags|DT_NOPREFIX);
    SelectObject(dc,previous);DeleteObject(font);
}
static void bootstrap_box(HDC dc,RECT area,COLORREF color,int radius) {
    HBRUSH brush=CreateSolidBrush(color);
    HGDIOBJ old_brush=SelectObject(dc,brush),old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
    if(radius)RoundRect(dc,area.left,area.top,area.right,area.bottom,radius,radius);
    else FillRect(dc,&area,brush);
    SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(brush);
}
static void bootstrap_draw_error(HDC dc,int width,int height) {
    int saved=SaveDC(dc);
    SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,840,410,NULL);SetViewportExtEx(dc,width,height,NULL);
    bootstrap_box(dc,(RECT){0,0,840,410},RGB(47,114,136),36);
    bootstrap_box(dc,(RECT){2,2,838,408},RGB(5,22,36),34);
    bootstrap_box(dc,(RECT){28,24,72,68},RGB(13,47,63),20);
    HPEN pen=CreatePen(PS_SOLID,2,RGB(255,204,123));HGDIOBJ old_pen=SelectObject(dc,pen);
    MoveToEx(dc,50,31,NULL);LineTo(dc,37,57);LineTo(dc,63,57);LineTo(dc,50,31);
    MoveToEx(dc,50,40,NULL);LineTo(dc,50,47);MoveToEx(dc,50,51,NULL);LineTo(dc,50,53);
    SelectObject(dc,old_pen);DeleteObject(pen);
    bootstrap_text(dc,L"SO5 PS4RT-WIN",(RECT){86,24,760,68},23,FW_BOLD,RGB(240,247,252),DT_SINGLELINE|DT_VCENTER);
    bootstrap_box(dc,(RECT){778,28,812,64},RGB(24,48,64),16);
    bootstrap_text(dc,L"×",(RECT){778,28,812,64},20,FW_BOLD,RGB(240,247,252),DT_SINGLELINE|DT_CENTER|DT_VCENTER);
    bootstrap_box(dc,(RECT){28,85,812,86},RGB(33,76,95),0);
    bootstrap_box(dc,(RECT){32,107,808,310},RGB(12,38,54),18);
    bootstrap_text(dc,bootstrap_error_text,(RECT){48,123,792,294},17,FW_NORMAL,RGB(184,207,219),DT_WORDBREAK|DT_END_ELLIPSIS);
    bootstrap_box(dc,(RECT){32,322,808,323},RGB(33,76,95),0);
    bootstrap_box(dc,(RECT){588,343,808,389},RGB(82,207,244),22);
    bootstrap_text(dc,L"OK",(RECT){588,343,808,389},18,FW_BOLD,RGB(2,21,31),DT_SINGLELINE|DT_CENTER|DT_VCENTER);
    RestoreDC(dc,saved);
}
static void bootstrap_copy_error(HWND window) {
    SIZE_T bytes=((SIZE_T)lstrlenW(bootstrap_error_text)+1)*sizeof(WCHAR);
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!memory)return;
    void *data=GlobalLock(memory);if(!data){GlobalFree(memory);return;}
    CopyMemory(data,bootstrap_error_text,bytes);GlobalUnlock(memory);
    if(OpenClipboard(window)) {
        EmptyClipboard();if(SetClipboardData(CF_UNICODETEXT,memory))memory=NULL;CloseClipboard();
    }
    if(memory)GlobalFree(memory);
}
static LRESULT CALLBACK bootstrap_error_proc(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    if(message==WM_ERASEBKGND)return 1;
    if(message==WM_PAINT) {
        PAINTSTRUCT paint;HDC dc=BeginPaint(window,&paint);RECT area;GetClientRect(window,&area);
        HDC buffer=CreateCompatibleDC(dc);HBITMAP bitmap=CreateCompatibleBitmap(dc,area.right,area.bottom);
        if(buffer && bitmap) {
            HGDIOBJ old=SelectObject(buffer,bitmap);bootstrap_draw_error(buffer,area.right,area.bottom);
            BitBlt(dc,0,0,area.right,area.bottom,buffer,0,0,SRCCOPY);SelectObject(buffer,old);
        }else bootstrap_draw_error(dc,area.right,area.bottom);
        if(bitmap)DeleteObject(bitmap);if(buffer)DeleteDC(buffer);EndPaint(window,&paint);return 0;
    }
    if(message==WM_KEYDOWN) {
        if(wparam==VK_RETURN || wparam==VK_ESCAPE){DestroyWindow(window);return 0;}
        if(wparam=='C' && (GetKeyState(VK_CONTROL)&0x8000)){bootstrap_copy_error(window);return 0;}
    }
    if(message==WM_LBUTTONUP) {
        RECT area;GetClientRect(window,&area);
        int x=(short)LOWORD(lparam)*840/(area.right?area.right:1),y=(short)HIWORD(lparam)*410/(area.bottom?area.bottom:1);
        if((x>=588&&x<=808&&y>=343&&y<=389)||(x>=778&&x<=812&&y>=28&&y<=64))DestroyWindow(window);
        return 0;
    }
    if(message==WM_NCHITTEST) {
        POINT point={(short)LOWORD(lparam),(short)HIWORD(lparam)};ScreenToClient(window,&point);
        RECT area;GetClientRect(window,&area);
        int x=point.x*840/(area.right?area.right:1),y=point.y*410/(area.bottom?area.bottom:1);
        return y>0&&y<85&&x<770?HTCAPTION:HTCLIENT;
    }
    if(message==WM_CLOSE){DestroyWindow(window);return 0;}
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wparam,lparam);
}
static HWND bootstrap_error_window(HINSTANCE instance,const WCHAR *text) {
    bootstrap_error_text=text;
    WNDCLASSW wc={0};wc.lpfnWndProc=bootstrap_error_proc;wc.hInstance=instance;
    wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.lpszClassName=bootstrap_popup_class;
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return NULL;
    POINT pointer={0};GetCursorPos(&pointer);MONITORINFO monitor={0};monitor.cbSize=sizeof(monitor);
    if(!GetMonitorInfoW(MonitorFromPoint(pointer,MONITOR_DEFAULTTOPRIMARY),&monitor))return NULL;
    HDC screen=GetDC(NULL);int dpi=screen?GetDeviceCaps(screen,LOGPIXELSX):96;if(screen)ReleaseDC(NULL,screen);
    int width=MulDiv(840,dpi,96),height=MulDiv(410,dpi,96);
    int available_w=monitor.rcWork.right-monitor.rcWork.left-48,available_h=monitor.rcWork.bottom-monitor.rcWork.top-48;
    if(width>available_w){height=MulDiv(height,available_w,width);width=available_w;}
    if(height>available_h){width=MulDiv(width,available_h,height);height=available_h;}
    if(width<1||height<1)return NULL;
    HWND window=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,L"SO5 PS4RT-WIN",WS_POPUP,
        monitor.rcWork.left+(available_w+48-width)/2,monitor.rcWork.top+(available_h+48-height)/2,
        width,height,NULL,NULL,instance,NULL);
    if(window)SetWindowRgn(window,CreateRoundRectRgn(0,0,width+1,height+1,MulDiv(36,width,840),MulDiv(36,height,410)),FALSE);
    return window;
}
static void bootstrap_show_error(HINSTANCE instance,const WCHAR *text) {
    HWND window=bootstrap_error_window(instance,text);
    if(!window) { // Last-resort OS message if the themed window itself cannot be created.
        MessageBoxW(NULL,text,L"SO5 PS4RT-WIN",MB_OK|MB_ICONERROR);return;
    }
    ShowWindow(window,SW_SHOWNORMAL);UpdateWindow(window);SetForegroundWindow(window);
    MSG event;while(GetMessageW(&event,NULL,0,0)>0){TranslateMessage(&event);DispatchMessageW(&event);}
}
static int bootstrap_popup_self_test(HINSTANCE instance) {
    HWND window=bootstrap_error_window(instance,L"The launcher could not start.\n\nExample: bin\\Star Ocean 5 Launcher.exe\n\nThis is a read-only UI test.");
    if(!window)return 1;
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=840;
    info.bmiHeader.biHeight=-410;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    HDC dc=CreateCompatibleDC(NULL);void *pixels=NULL;
    HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);
    int result=2;
    if(dc&&bitmap&&pixels) {
        HGDIOBJ old=SelectObject(dc,bitmap);bootstrap_draw_error(dc,840,410);GdiFlush();
        BITMAPFILEHEADER header={0};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER);
        DWORD size=840*410*4;header.bfSize=header.bfOffBits+size;
        HANDLE file=CreateFileW(L"bootstrap-popup.bmp",GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(file!=INVALID_HANDLE_VALUE) {
            DWORD written;result=WriteFile(file,&header,sizeof(header),&written,NULL)&&written==sizeof(header)&&
                WriteFile(file,&info.bmiHeader,sizeof(BITMAPINFOHEADER),&written,NULL)&&written==sizeof(BITMAPINFOHEADER)&&
                WriteFile(file,pixels,size,&written,NULL)&&written==size?0:3;CloseHandle(file);
        }
        SelectObject(dc,old);
    }
    if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);
    SendMessageW(window,WM_KEYDOWN,VK_ESCAPE,0);if(IsWindow(window))result=4;
    return result;
}
