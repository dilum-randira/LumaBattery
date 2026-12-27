#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <winioctl.h>
#include <initguid.h>
#include <poclass.h>
#include <stdlib.h>
#include <limits.h>
#include <stdio.h>
#include <wchar.h>

extern double percentage(unsigned, unsigned, int);
extern double wear(double);
typedef struct {
    BATTERY_INFORMATION info;
    BATTERY_STATUS status;
    ULONG temp;
    BOOL live;
} Pack;
static Pack packs[16];
static int count, selected, dpi;

static int px(int n) { return MulDiv(n,dpi,96); }

static BOOL query(HANDLE h,DWORD code,void *in,DWORD il,void *out,DWORD ol) {
    DWORD got=0;
    return DeviceIoControl(h,code,in,il,out,ol,&got,NULL) && got>=ol;
}
#define READ(code,in,out) query(h,code,&(in),sizeof(in),&(out),sizeof(out))

static void sample(void) {
    count=0;
    HDEVINFO set=SetupDiGetClassDevsW(&GUID_DEVICE_BATTERY,NULL,NULL,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE);
    if(set==INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA dev={sizeof(dev)};
    for(DWORD i=0;count<16 && SetupDiEnumDeviceInterfaces(set,NULL,&GUID_DEVICE_BATTERY,i,&dev);i++) {
        DWORD bytes=0;
        SetupDiGetDeviceInterfaceDetailW(set,&dev,NULL,0,&bytes,NULL);
        if(bytes<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        PSP_DEVICE_INTERFACE_DETAIL_DATA_W path=calloc(1,bytes);
        if(!path) break;
        path->cbSize=sizeof(*path);
        HANDLE h=INVALID_HANDLE_VALUE;
        if(SetupDiGetDeviceInterfaceDetailW(set,&dev,path,bytes,NULL,NULL))
            h=CreateFileW(path->DevicePath,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
        free(path);
        if(h==INVALID_HANDLE_VALUE) continue;
        BATTERY_QUERY_INFORMATION q={0};
        DWORD wait=0;
        Pack p={0};
        q.InformationLevel=BatteryInformation;
        if(READ(IOCTL_BATTERY_QUERY_TAG,wait,q.BatteryTag) && q.BatteryTag &&
           READ(IOCTL_BATTERY_QUERY_INFORMATION,q,p.info) &&
           (p.info.Capabilities&BATTERY_SYSTEM_BATTERY) && !(p.info.Capabilities&BATTERY_IS_SHORT_TERM)) {
            BATTERY_WAIT_STATUS w={0};
            w.BatteryTag=q.BatteryTag;
            w.HighCapacity=0xffffffff;
            p.live=READ(IOCTL_BATTERY_QUERY_STATUS,w,p.status);
            q.InformationLevel=BatteryTemperature;
            if(!READ(IOCTL_BATTERY_QUERY_INFORMATION,q,p.temp)) p.temp=0;
            packs[count++]=p;
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    if(selected>=count) selected=0;
}

#define BG RGB(12,20,32)
#define PANEL RGB(25,38,55)
#define INK RGB(239,245,252)
#define DIM RGB(170,190,211)
#define MINT RGB(99,235,190)
#define BLUE RGB(117,190,255)
static void box(HDC dc,int x,int y,int w,int h,int r,COLORREF color) {
    HBRUSH b=CreateSolidBrush(color);
    HGDIOBJ old=SelectObject(dc,b);
    RoundRect(dc,px(x),px(y),px(x+w),px(y+h),px(r),px(r));
    SelectObject(dc,old); DeleteObject(b);
}
static void label(HDC dc,int x,int y,int size,int weight,COLORREF c,const WCHAR *s) {
    HFONT font=CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    HGDIOBJ old=SelectObject(dc,font);
    SetTextColor(dc,c); TextOutW(dc,px(x),px(y),s,(int)wcslen(s));
    SelectObject(dc,old); DeleteObject(font);
}
static void meter(HDC dc,int x,const WCHAR *name,double v,COLORREF c) {
    WCHAR s[48]=L"Unavailable";
    if(v>=0) swprintf_s(s,48,L"%.1f%%",v);
    box(dc,x,102,282,146,22,PANEL);
    label(dc,x+20,120,16,500,DIM,name);
    label(dc,x+18,146,v<0?27:40,600,c,s);
    box(dc,x+20,215,242,8,8,RGB(55,72,91));
    if(v>0) box(dc,x+20,215,(int)(2.42*(v>100?100:v)),8,8,c);
}
static void field(HDC dc,int i,const WCHAR *title,BOOL ok,double v,const WCHAR *fmt) {
    int x=46+300*(i%2),y=283+63*(i/2);
    WCHAR s[64]=L"Unavailable";
    if(ok) swprintf_s(s,64,fmt,v);
    label(dc,x,y,14,400,DIM,title); label(dc,x,y+19,20,600,INK,s);
}
static BOOL known(ULONG v){return v && v!=0xffffffff;}
static void draw(HDC dc) {
    SelectObject(dc,GetStockObject(NULL_PEN)); SetBkMode(dc,TRANSPARENT);
    box(dc,0,0,640,604,0,BG);
    label(dc,28,22,28,650,INK,L"LumaBattery");
    if(!count) {
        label(dc,28,121,23,600,INK,L"No readable laptop battery");
        label(dc,28,166,16,400,DIM,L"Check the Windows battery driver. Retrying every 15 seconds.");
        return;
    }
    Pack p=packs[selected];
    BATTERY_INFORMATION a=p.info;
    BATTERY_STATUS b=p.status;
    BOOL absolute=!(a.Capabilities&BATTERY_CAPACITY_RELATIVE);
    WCHAR info[100];
    const WCHAR *state=!p.live?L"Status unavailable":b.PowerState&BATTERY_CHARGING?L"Charging":
        b.PowerState&BATTERY_DISCHARGING?L"Discharging":b.PowerState&BATTERY_POWER_ON_LINE?L"Plugged in":L"On battery";
    swprintf_s(info,100,L"Battery %d of %d   ·   %s",selected+1,count,state);
    label(dc,30,62,16,500,MINT,info);
    if(count>1) label(dc,421,62,15,500,BLUE,L"Next battery  →  Right key");
    double health=percentage(a.FullChargedCapacity,a.DesignedCapacity,0);
    double charge=p.live?percentage(b.Capacity,a.FullChargedCapacity,1):-1;
    meter(dc,28,L"Current charge",charge>100?100:charge,BLUE);
    meter(dc,330,L"Estimated health",health,MINT);
    box(dc,28,264,584,265,22,PANEL);
    field(dc,0,L"Design capacity",absolute&&known(a.DesignedCapacity),a.DesignedCapacity/1000.,L"%.2f Wh");
    field(dc,1,L"Full charge capacity",absolute&&known(a.FullChargedCapacity),a.FullChargedCapacity/1000.,L"%.2f Wh");
    field(dc,2,L"Estimated wear",health>=0,wear(health),L"%.1f%%");
    field(dc,3,L"Cycle count",known(a.CycleCount),a.CycleCount,L"%.0f");
    field(dc,4,L"Battery power (+ in / − out)",absolute&&p.live&&b.Rate!=LONG_MIN,b.Rate/1000.,L"%+.2f W");
    field(dc,5,L"Voltage",p.live&&known(b.Voltage),b.Voltage/1000.,L"%.2f V");
    field(dc,6,L"Temperature",known(p.temp),p.temp/10.-273.15,L"%.1f °C");
    field(dc,7,L"Remaining energy",absolute&&p.live&&b.Capacity!=0xffffffff,b.Capacity/1000.,L"%.2f Wh");
    label(dc,29,546,15,400,DIM,L"Health = full charge capacity ÷ design capacity. Readings come from Windows.");
    label(dc,29,570,14,400,DIM,L"Refreshes every 15 seconds   ·   F5 to refresh now");
}
static LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp) {
    switch(msg) {
    case WM_CREATE:
        sample(); SetTimer(win,1,15000,NULL); return 0;
    case WM_KEYDOWN:
        if(wp==VK_RIGHT&&count) {selected=(selected+1)%count; InvalidateRect(win,NULL,FALSE); return 0;}
        if(wp!=VK_F5) break;
        sample(); InvalidateRect(win,NULL,FALSE); return 0;
    case WM_TIMER:
        if(!IsIconic(win)) {sample(); InvalidateRect(win,NULL,FALSE);} return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC screen=BeginPaint(win,&ps),dc=CreateCompatibleDC(screen);
        HBITMAP bmp=CreateCompatibleBitmap(screen,px(640),px(604));
        HGDIOBJ old=SelectObject(dc,bmp);
        draw(dc); BitBlt(screen,0,0,px(640),px(604),dc,0,0,SRCCOPY);
        SelectObject(dc,old); DeleteObject(bmp); DeleteDC(dc);
        EndPaint(win,&ps); return 0;
    }
    case WM_DESTROY: KillTimer(win,1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(win,msg,wp,lp);
}
int dashboard(int test) {
    SetProcessDPIAware();
    HDC screen=GetDC(NULL); dpi=GetDeviceCaps(screen,LOGPIXELSX); ReleaseDC(NULL,screen);
    WNDCLASSW cls={0};
    cls.lpfnWndProc=proc; cls.hInstance=GetModuleHandleW(NULL);
    cls.lpszClassName=L"LumaBatteryWindow"; cls.hCursor=LoadCursorW(NULL,IDC_ARROW);
    if(!RegisterClassW(&cls)) return 1;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect={0,0,px(640),px(604)};
    AdjustWindowRect(&rect,style,FALSE);
    HWND win=CreateWindowW(cls.lpszClassName,L"LumaBattery",style,CW_USEDEFAULT,CW_USEDEFAULT,
        rect.right-rect.left,rect.bottom-rect.top,NULL,NULL,cls.hInstance,NULL);
    if(!win) return 2;
    if(test) { DestroyWindow(win); return 0; }
    ShowWindow(win,SW_SHOW);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg); DispatchMessageW(&msg);}
    return 0;
}
