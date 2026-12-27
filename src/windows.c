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
#include <shellapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <math.h>
#include <wchar.h>

extern double percentage(unsigned, unsigned, int);
extern double average_watts(double, double);
extern double wear(double);
typedef struct {
    BATTERY_INFORMATION info;
    BATTERY_STATUS status;
    ULONG temp;
    BOOL live;
    WCHAR model[80], maker[80];
    ULONG estimate;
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
            q.InformationLevel=BatteryDeviceName;
            DWORD len=0;
            if(!DeviceIoControl(h,IOCTL_BATTERY_QUERY_INFORMATION,&q,sizeof q,p.model,sizeof p.model-2,&len,NULL)) p.model[0]=0;
            q.InformationLevel=BatteryManufactureName;
            if(!DeviceIoControl(h,IOCTL_BATTERY_QUERY_INFORMATION,&q,sizeof q,p.maker,sizeof p.maker-2,&len,NULL)) p.maker[0]=0;
            q.InformationLevel=BatteryEstimatedTime;
            if(!READ(IOCTL_BATTERY_QUERY_INFORMATION,q,p.estimate)) p.estimate=0;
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
    HFONT font=CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
    HGDIOBJ old=SelectObject(dc,font);
    SetTextColor(dc,c); TextOutW(dc,px(x),px(y),s,(int)wcslen(s));
    SelectObject(dc,old); DeleteObject(font);
}

#define WIDTH 760
#define HEIGHT 570
#define KEY L"Software\\LumaBattery"
#define TRAY (WM_APP+7)
static NOTIFYICONDATAW tray;
static int tab,limit,low,last,points,days;
static BOOL testing,glass,light,hasTray;
static ULONG initial;
static ULONGLONG start;
static double watts[120];
static WCHAR result[128]=L"Unplug, then start a test. Keep the same workload for 5+ minutes.";
typedef struct { DWORD date,full,design; } Entry;
static Entry history[30];
static WCHAR slot[80];
static DWORD identity;
static double charge,health;
static BOOL known(ULONG v){return v && v!=0xffffffff;}
static BOOL absolute(Pack p){return !(p.info.Capabilities&BATTERY_CAPACITY_RELATIVE);}
static BOOL batteryOnly(Pack p){
    return count && p.live && absolute(p) && known(p.status.Capacity)
        && (p.status.PowerState&BATTERY_DISCHARGING) && !(p.status.PowerState&BATTERY_POWER_ON_LINE);
}
static void stopTest(void){
    start=0;
    wcscpy_s(result,128,L"Test interrupted. Keep the same battery discharging throughout.");
}
static void persist(void){
    if(!testing && *slot) RegSetKeyValueW(HKEY_CURRENT_USER,KEY,slot,REG_BINARY,history,days*sizeof(Entry));
}
static void track(BOOL timer){
    sample();
    Pack p=count?packs[selected]:(Pack){0};
    DWORD id=count?p.info.DesignedCapacity^(selected+1):0;
    for(int i=0;p.model[i];i++) id=id*31+p.model[i];
    if(identity!=id || !count){
        identity=id; days=points=last=0;
        if(start) stopTest();
        swprintf_s(slot,80,L"Health-%08lX",id);
        DWORD size=sizeof history;
        if(count && !testing && !RegGetValueW(HKEY_CURRENT_USER,KEY,slot,RRF_RT_REG_BINARY,NULL,history,&size))
            days=(int)(size/sizeof(Entry));
    }
    health=percentage(p.info.FullChargedCapacity,p.info.DesignedCapacity,0);
    charge=p.live?percentage(p.status.Capacity,p.info.FullChargedCapacity,1):-1;
    if(charge>100) charge=100;
    if(start && !batteryOnly(p)) stopTest();
    if(!count) return;
    if(health>=0 && timer){
        SYSTEMTIME now; GetLocalTime(&now);
        DWORD date=now.wYear*10000+now.wMonth*100+now.wDay;
        if(!days || history[days-1].date!=date){
            if(days==30){memmove(history,history+1,29*sizeof(Entry));days--;}
            history[days++]=(Entry){date,p.info.FullChargedCapacity,p.info.DesignedCapacity};
            persist();
        }
    }
    if(timer){
        if(points==120){memmove(watts,watts+1,119*sizeof(double));points--;}
        watts[points++]=p.live&&absolute(p)&&p.status.Rate!=LONG_MIN?p.status.Rate/1000.:NAN;
    }
    int alert=charge<0?0:limit && charge>=limit && (p.status.PowerState&BATTERY_POWER_ON_LINE)?1:
        low && charge<=20 && (p.status.PowerState&BATTERY_DISCHARGING)?2:0;
    if(alert && alert!=last && !testing){
        tray.uFlags=NIF_INFO;
        wcscpy_s(tray.szInfoTitle,64,L"LumaBattery");
        swprintf_s(tray.szInfo,256,alert==1?L"Charge target reached at %.1f%%.":L"Battery low at %.1f%%.",charge);
        tray.dwInfoFlags=NIIF_INFO;
        if(!hasTray || !Shell_NotifyIconW(NIM_MODIFY,&tray)) MessageBeep(MB_ICONINFORMATION);
    }
    last=alert;
}
static void exportCsv(HWND w){
    WCHAR file[MAX_PATH]=L"LumaBattery-health.csv";
    OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=w;of.lpstrFile=file;
    of.nMaxFile=MAX_PATH;of.lpstrFilter=L"CSV files\0*.csv\0";of.lpstrDefExt=L"csv";
    of.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetSaveFileNameW(&of)) return;
    FILE *fp=NULL;
    if(!_wfopen_s(&fp,file,L"w")){
        fprintf(fp,"date,health_percent,full_raw,design_raw,unit\n");
        for(int i=0;i<days;i++){
            Entry e=history[i];
            fprintf(fp,"%08lu,%.2f,%lu,%lu,%s\n",e.date,percentage(e.full,e.design,0),e.full,e.design,absolute(packs[selected])?"mWh":"relative");
        }
        int bad=ferror(fp);
        if(!fclose(fp)&&!bad) return;
    }
    MessageBoxW(w,L"Could not save the report.",L"LumaBattery",MB_ICONERROR);
}
static COLORREF ink,dim,accent,blue,panel,base,edge;
typedef struct { RECT rect; int id; } Button;
static Button buttons[18];
static int nb,hover;
static void card(HDC d,int x,int y,int w,int h){
    box(d,x,y,w,h,23,edge);box(d,x+1,y+1,w-2,h-2,22,panel);
}
static void button(HDC d,int id,int x,int y,int w,const WCHAR *s,BOOL active){
    buttons[nb++]=(Button){{px(x),px(y),px(x+w),px(y+34)},id};
    box(d,x,y,w,34,29,active?accent:hover==id?edge:panel);
    label(d,x+14,y+7,14,600,active?RGB(7,34,43):ink,s);
}
static void value(HDC d,int x,int y,const WCHAR *name,BOOL ok,double v,const WCHAR *fmt){
    WCHAR s[60]=L"Unavailable";
    if(ok) swprintf_s(s,60,fmt,v);
    label(d,x,y,14,400,dim,name);label(d,x,y+21,19,600,ink,s);
}
static void ring(HDC d,int x,double val,COLORREF c,const WCHAR *name,const WCHAR *sub){
    card(d,x,90,344,154);
    int cx=x+76,cy=167;
    for(int k=0;k<2;k++){
        HPEN pen=CreatePen(PS_SOLID,px(9),k?c:edge);
        HGDIOBJ old=SelectObject(d,pen);
        for(int i=0;i<=360 && (!k || i<=val*3.6);i++){
            double r=i*.01745329252;
            int a=px(cx)+(int)(px(51)*sin(r)),b=px(cy)-(int)(px(51)*cos(r));
            if(i) LineTo(d,a,b);else MoveToEx(d,a,b,NULL);
        }
        SelectObject(d,old); DeleteObject(pen);
    }
    WCHAR s[60]=L"—";if(val>=0)swprintf_s(s,60,L"%.1f%%",val);
    SetTextAlign(d,TA_CENTER);label(d,cx,cy-13,21,650,ink,s);SetTextAlign(d,TA_LEFT);
    label(d,x+150,132,17,600,ink,name);label(d,x+150,164,15,400,c,sub);
}
static void graph(HDC d,BOOL daily,int y){
    int n=daily?days:points;
    double a[120],lo=0,hi=0;int valid=0;
    for(int i=0;i<n;i++){
        a[i]=daily?percentage(history[i].full,history[i].design,0):watts[i];
        if(!isfinite(a[i]))continue;
        if(!valid && daily) lo=hi=a[i];
        lo=fmin(lo,a[i]);hi=fmax(hi,a[i]);valid++;
    }
    if(!valid){label(d,54,y+34,16,400,dim,L"No readings available yet");return;}
    if(hi-lo<1){hi+=.5;lo-=.5;}
    WCHAR s[80];
    for(int i=0;i<3;i++){
        box(d,54,y+45*i,554,2,0,edge);
        swprintf_s(s,80,daily?L"%.1f%%":L"%+.1f W",hi-(hi-lo)*i/2);
        label(d,624,y+45*i-10,14,400,dim,s);
    }
    HPEN pen=CreatePen(PS_SOLID,px(3),daily?accent:blue);
    HGDIOBJ old=SelectObject(d,pen);
    for(int i=0;i<n;i++)if(isfinite(a[i])){
        int x=54+i*552/(n>1?n-1:1),v=y+(int)(90*(hi-a[i])/(hi-lo));
        if(i&&isfinite(a[i-1])) LineTo(d,px(x),px(v));
        else MoveToEx(d,px(x),px(v),NULL);
        if(daily||i==n-1)box(d,x-4,v-4,9,9,9,daily?accent:blue);
    }
    SelectObject(d,old);DeleteObject(pen);
}

static void draw(HDC d){
    nb=0;
    ink=light?RGB(17,35,59):INK;dim=light?RGB(57,79,102):DIM;
    accent=light?RGB(81,214,181):MINT;blue=light?RGB(42,97,178):BLUE;
    base=light?RGB(222,235,249):RGB(10,19,37);
    panel=light?RGB(245,250,255):RGB(29,44,68);
    edge=light?RGB(182,206,225):RGB(61,82,111);
    SelectObject(d,GetStockObject(NULL_PEN));SetBkMode(d,TRANSPARENT);
    box(d,0,0,WIDTH,HEIGHT,0,base);
    box(d,28,30,35,22,9,accent);box(d,64,36,4,10,4,accent);
    box(d,33,35,25,12,4,base);box(d,35,37,16,8,3,accent);
    label(d,79,24,23,650,ink,L"LumaBattery");
    button(d,1,254,23,103,L"Overview",tab==0);
    button(d,2,363,23,88,L"Trends",tab==1);
    button(d,3,457,23,76,L"Tools",tab==2);
    button(d,4,647,23,85,light?L"Dark":L"Light",0);
    if(!count){
        label(d,32,122,24,600,ink,L"No readable laptop battery");
        label(d,32,168,16,400,dim,L"Check the battery driver or press F5 to retry. Refreshes every 15 seconds.");
        return;
    }
    Pack p=packs[selected];BATTERY_INFORMATION a=p.info;BATTERY_STATUS b=p.status;
    BOOL absCap=absolute(p),power=absCap&&p.live&&b.Rate!=LONG_MIN;
    WCHAR s[160],t[90];
    if(tab==0){
        const WCHAR *state=!p.live?L"Status unavailable":b.PowerState&BATTERY_CHARGING?L"Charging":
            b.PowerState&BATTERY_DISCHARGING?L"Discharging":b.PowerState&BATTERY_POWER_ON_LINE?L"Plugged in":L"On battery";
        wcscpy_s(s,160,L"Capacity unknown");
        if(health>=0)swprintf_s(s,160,L"%.1f%% estimated wear",wear(health));
        ring(d,28,charge,blue,L"Current charge",state);
        ring(d,388,health,light?RGB(13,125,105):accent,L"Estimated health",s);
        card(d,28,260,704,221);
        value(d,51,278,L"Design capacity",absCap&&known(a.DesignedCapacity),a.DesignedCapacity/1000.,L"%.2f Wh");
        value(d,279,278,L"Full charge capacity",absCap&&known(a.FullChargedCapacity),a.FullChargedCapacity/1000.,L"%.2f Wh");
        value(d,509,278,L"Energy left",absCap&&p.live&&b.Capacity!=0xffffffff,b.Capacity/1000.,L"%.2f Wh");
        value(d,51,344,L"Battery power",power,b.Rate/1000.,L"%+.2f W");
        value(d,279,344,L"Voltage",p.live&&known(b.Voltage),b.Voltage/1000.,L"%.2f V");
        value(d,509,344,L"Temperature",known(p.temp),p.temp/10.-273.15,L"%.1f °C");
        value(d,51,410,L"Cycle count",known(a.CycleCount),a.CycleCount,L"%.0f");
        double minutes=known(p.estimate)?p.estimate/60.:power&&b.Rate<0&&b.Capacity!=0xffffffff?-60.*b.Capacity/b.Rate:0;
        value(d,279,410,L"Estimated runtime",batteryOnly(p)&&minutes>0,minutes,L"~ %.0f min");
        label(d,509,410,14,400,dim,L"Capacity vs. design");
        label(d,509,431,18,600,ink,health<0?L"Unavailable":health<80?L"Below 80%":L"80% or higher");
    }else if(tab==1){
        card(d,28,82,704,183);
        label(d,52,98,18,600,ink,L"Battery power");
        label(d,264,101,14,400,dim,L"Latest 120 samples    /    + charging     − discharging");
        graph(d,0,148);
        card(d,28,279,704,209);
        label(d,52,295,18,600,ink,L"Health history");
        if(days)swprintf_s(s,160,L"%08lu   →   %08lu    ·    %d recorded days",history[0].date,history[days-1].date,days);
        else wcscpy_s(s,160,L"Waiting for capacity readings");
        label(d,252,299,14,400,dim,s);
        graph(d,1,345);
        label(d,52,453,14,400,dim,L"First reading each day, stored locally for up to 30 recorded days.");
    }else{
        card(d,28,82,704,131);
        label(d,50,97,19,600,ink,L"Charge reminders");
        label(d,50,127,14,400,dim,L"Choose a notification target. This does not limit charging.");
        button(d,10,50,158,62,L"Off",!limit);
        for(int i=0;i<3;i++){swprintf_s(t,90,L"%d%%",80+i*10);button(d,11+i,120+80*i,158,73,t,limit==80+i*10);}
        button(d,14,493,158,209,low?L"Low alert at 20%  ·  On":L"Low alert at 20%  ·  Off",low);
        card(d,28,227,704,138);
        label(d,50,243,19,600,ink,L"Battery drain test");
        if(start)swprintf_s(s,160,L"Running for %llu min    ·    %.3f Wh used",(GetTickCount64()-start)/60000,((double)initial-b.Capacity)/1000.);
        label(d,50,275,15,400,dim,start?s:result);
        button(d,15,50,310,134,start?L"Finish test":L"Start test",1);
        label(d,212,317,14,400,dim,L"Measures total laptop drain. Reconnecting cancels the test.");
        card(d,28,380,704,105);
        label(d,50,393,18,600,ink,L"Local records");
        button(d,16,50,433,147,L"Export CSV",0);
        button(d,17,207,433,150,L"Clear history",0);
        button(d,18,483,433,220,L"Windows power settings",0);
    }
    swprintf_s(s,160,L"Battery %d/%d    ·    %.22ls  %.26ls",selected+1,count,p.maker,p.model);
    label(d,30,505,14,500,ink,s);
    label(d,30,529,13,400,dim,L"F5 refresh    ·    Minimize to tray for reminders    ·    Close to quit");
    if(count>1)button(d,19,568,504,164,L"Next battery",0);
}
static void paint(HDC screen){
    int w=px(WIDTH),h=px(HEIGHT);
    BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;
    bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    DWORD *bits=NULL;
    HDC dc=CreateCompatibleDC(screen);
    HBITMAP bmp=CreateDIBSection(screen,&bi,DIB_RGB_COLORS,(void**)&bits,NULL,0);
    if(!bmp||!dc){if(bmp)DeleteObject(bmp);if(dc)DeleteDC(dc);return;}
    HGDIOBJ old=SelectObject(dc,bmp);
    draw(dc);GdiFlush();
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        DWORD *v=bits+y*w+x;
        COLORREF color=RGB((*v>>16)&255,(*v>>8)&255,*v&255);
        int a=glass?(color==base?190:color==panel?213:255):255;
        int tint=color==base||color==panel?((w-x)*14/w+(h-y)*9/h):0;
        int r=GetRValue(color),g=GetGValue(color),b=GetBValue(color);
        if(light)r-=tint/2;else {g+=tint/2;b+=tint;}
        *v=((DWORD)a<<24)|((r*a/255)<<16)|((g*a/255)<<8)|(b*a/255);
    }
    BitBlt(screen,0,0,w,h,dc,0,0,SRCCOPY);
    SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
}
static void theme(HWND w){
    BOOL dark=!light;int type=3;
    DwmSetWindowAttribute(w,20,&dark,sizeof dark);
    MARGINS margins={-1};
    glass=SUCCEEDED(DwmSetWindowAttribute(w,38,&type,sizeof type))&&SUCCEEDED(DwmExtendFrameIntoClientArea(w,&margins));
}
static void action(HWND w,int id){
    if(id>=1&&id<=3)tab=id-1;
    if(id==4){light=!light;theme(w);}
    if(id>=10&&id<=13){limit=id==10?0:80+(id-11)*10;last=0;}
    if(id==14){low=!low;last=0;}
    if(id==19&&count){selected=(selected+1)%count;track(FALSE);}
    if(id==15){
        BOOL running=start!=0;
        track(FALSE);
        if(running && start){
            double secs=(GetTickCount64()-start)/1000.;
            double used=((double)initial-packs[selected].status.Capacity)/1000.;
            if(average_watts(used,secs)<0)wcscpy_s(result,128,L"Too little change. Try again for at least 5 minutes.");
            else swprintf_s(result,128,L"%.1f min    ·    %.3f Wh used    ·    %.2f W average",secs/60,used,average_watts(used,secs));
            start=0;
        }else if(!running){
            if(batteryOnly(packs[selected])){initial=packs[selected].status.Capacity;start=GetTickCount64();}
            else wcscpy_s(result,128,L"Requires unplugged discharge and a valid energy reading.");
        }
    }
    if(id==16&&days) exportCsv(w);
    if(id==16&&!days)MessageBoxW(w,L"No health records to export.",L"LumaBattery",MB_OK);
    if(id==17&&MessageBoxW(w,L"Delete the selected battery’s saved health readings?",L"LumaBattery",MB_YESNO|MB_DEFBUTTON2)==IDYES){
        RegDeleteKeyValueW(HKEY_CURRENT_USER,KEY,slot);days=0;
    }
    if(id==18)ShellExecuteW(w,L"open",L"ms-settings:powersleep",NULL,NULL,SW_SHOW);
    if(id==4||(id>=10&&id<=14)){
        DWORD prefs=limit|(low<<8)|(light<<9);
        RegSetKeyValueW(HKEY_CURRENT_USER,KEY,L"Preferences",REG_DWORD,&prefs,sizeof prefs);
        track(FALSE);
    }
    InvalidateRect(w,NULL,FALSE);
}

static UINT taskbarCreated;
static void addTray(HWND w){
    tray.cbSize=sizeof tray;tray.hWnd=w;tray.uID=1;tray.uCallbackMessage=TRAY;
    tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    tray.hIcon=LoadIconW(NULL,IDI_INFORMATION);
    wcscpy_s(tray.szTip,128,L"LumaBattery · Click to open");
    hasTray=Shell_NotifyIconW(NIM_ADD,&tray);
}
static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(taskbarCreated && msg==taskbarCreated){addTray(w);if(!hasTray)ShowWindow(w,SW_RESTORE);return 0;}
    switch(msg){
    case WM_CREATE:
        if(!testing){
            DWORD pref=0,size=sizeof pref;
            RegGetValueW(HKEY_CURRENT_USER,KEY,L"Preferences",RRF_RT_REG_DWORD,NULL,&pref,&size);
            limit=pref&255;if(limit!=80&&limit!=90&&limit!=100)limit=0;
            low=(pref>>8)&1;light=(pref>>9)&1;
            taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
            addTray(w);SetTimer(w,1,15000,NULL);
        }
        theme(w);track(TRUE);return 0;
    case WM_MOUSEMOVE:case WM_LBUTTONUP:{
        POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)};int id=0;
        for(int i=0;i<nb;i++) if(PtInRect(&buttons[i].rect,pt))id=buttons[i].id;
        if(id) SetCursor(LoadCursorW(NULL,IDC_HAND));
        if(hover!=id){hover=id;InvalidateRect(w,NULL,FALSE);}
        if(id&&msg==WM_LBUTTONUP)action(w,id);
        return 0;
    }
    case WM_KEYDOWN:
        if(wp==VK_RIGHT&&count>1)action(w,19);
        if(wp=='1'||wp=='2'||wp=='3')action(w,(int)wp-'0');
        if(wp==VK_F5){track(FALSE);InvalidateRect(w,NULL,FALSE);}
        return 0;
    case WM_SIZE:
        if(wp==SIZE_MINIMIZED && hasTray)ShowWindow(w,SW_HIDE);
        return 0;
    case TRAY:
        if(lp==WM_LBUTTONUP||lp==WM_RBUTTONUP){ShowWindow(w,SW_RESTORE);SetForegroundWindow(w);}
        return 0;
    case WM_TIMER: track(TRUE);InvalidateRect(w,NULL,FALSE);return 0;
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);paint(dc);EndPaint(w,&ps);return 0;
    }
    case WM_DESTROY:
        if(hasTray)Shell_NotifyIconW(NIM_DELETE,&tray);
        KillTimer(w,1);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
int dashboard(int test) {
    testing=test; SetProcessDPIAware();
    HDC screen=GetDC(NULL); dpi=GetDeviceCaps(screen,LOGPIXELSX); ReleaseDC(NULL,screen);
    RECT work; if(SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0)){
        if(px(HEIGHT)>work.bottom-work.top-60) dpi=MulDiv(work.bottom-work.top-60,96,HEIGHT);
        if(px(WIDTH)>work.right-work.left-30) dpi=MulDiv(work.right-work.left-30,96,WIDTH);
    }
    WNDCLASSW cls={0};
    cls.lpfnWndProc=proc; cls.hInstance=GetModuleHandleW(NULL);
    cls.lpszClassName=L"LumaBatteryWindow"; cls.hCursor=LoadCursorW(NULL,IDC_ARROW);
    if(!RegisterClassW(&cls)) return 1;
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT rect={0,0,px(WIDTH),px(HEIGHT)};
    AdjustWindowRect(&rect,style,FALSE);
    HWND win=CreateWindowW(cls.lpszClassName,L"LumaBattery",style,CW_USEDEFAULT,CW_USEDEFAULT,
        rect.right-rect.left,rect.bottom-rect.top,NULL,NULL,cls.hInstance,NULL);
    if(!win) return 2;
    if(test) {
        HDC dc=GetDC(win);
        count=1;days=1;points=2;watts[0]=-10;watts[1]=4;
        history[0]=(Entry){20261227,30810,48000};
        charge=80.7;health=64.2;
        for(tab=0;tab<3;tab++){paint(dc);if(nb<4)return 3;}
        ReleaseDC(win,dc);DestroyWindow(win);return 0;
    }
    ShowWindow(win,SW_SHOW);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg); DispatchMessageW(&msg);}
    return 0;
}

