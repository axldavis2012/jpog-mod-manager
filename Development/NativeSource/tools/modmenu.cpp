#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <cstdio>
#include <vector>
#include <algorithm>
#include "../controller/vehicle_context.h"
#include "modmenu_gamepad.h"
static HMODULE instance;
static HWND owner,button,panel,contents,modsControl;
static GameContextReader uiState;static bool canConfigure=true;static bool modBrowserEnabled=true;static bool packageListEnabled=true;
static std::wstring root;
static void Step();
static void PlacePanel();
static void ApplyPanelShape();
static void ClosePanel();
static bool opened=false;
static DWORD threadID;
static HWND pauseControl,undoControl,toolsStatus,modList,saveStatus,pricingControl;
static ULONG_PTR graphicsToken;
static Gdiplus::Bitmap* hudIcons[4]{};
static HBRUSH panelBrush,fieldBrush;
static HFONT uiFont,titleFont;
// Flat, dark button used by the overlay panel so it does not look like a
// stock Windows dialog.
static LRESULT DrawFlat(DRAWITEMSTRUCT* draw){
    HDC dc=draw->hDC;RECT r=draw->rcItem;
    bool hot=(draw->itemState&ODS_SELECTED)!=0;
    HBRUSH fill=CreateSolidBrush(hot?RGB(84,126,66):RGB(38,54,44));
    FillRect(dc,&r,fill);DeleteObject(fill);
    HPEN edge=CreatePen(PS_SOLID,1,RGB(88,118,86));HGDIOBJ old=SelectObject(dc,edge);
    HGDIOBJ oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    Rectangle(dc,r.left,r.top,r.right,r.bottom);
    SelectObject(dc,oldBrush);SelectObject(dc,old);DeleteObject(edge);
    wchar_t text[128]{};GetWindowTextW(draw->hwndItem,text,128);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,(draw->itemState&ODS_DISABLED)?RGB(110,124,112):RGB(230,238,226));
    HGDIOBJ previous=SelectObject(dc,uiFont?uiFont:(HFONT)GetStockObject(DEFAULT_GUI_FONT));
    RECT inside=r;DrawTextW(dc,text,-1,&inside,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
    SelectObject(dc,previous);
    return TRUE;
}
static void LoadHUDIcons(){
 Gdiplus::GdiplusStartupInput input;
 if(Gdiplus::GdiplusStartup(&graphicsToken,&input,nullptr)!=Gdiplus::Ok)return;
 const wchar_t* names[]={L"pause",L"resume",L"undo",L"mods"};
 for(int i=0;i<4;++i){auto path=root+L"JPOGHUD\\"+names[i]+L".png";auto icon=new Gdiplus::Bitmap(path.c_str());if(icon->GetLastStatus()==Gdiplus::Ok)hudIcons[i]=icon;else delete icon;}
}
static std::vector<std::wstring> packageNames;
using ToolsRequest=void(__stdcall*)(int);
using ToolsState=int(__stdcall*)();
static ToolsRequest requestTool;
static std::wstring Report() {
    std::wstring text=L"INSTALLED ZIP PACKAGES\r\n";
    WIN32_FIND_DATAW entry{};
    HANDLE search=FindFirstFileW((root+L"Mods\\*.zip").c_str(),&entry);
    std::vector<std::wstring> names; int count=0;
    if(search!=INVALID_HANDLE_VALUE){do{if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)){names.push_back(entry.cFileName);++count;}}while(FindNextFileW(search,&entry));FindClose(search);}
    std::sort(names.begin(),names.end(),[](const std::wstring& a,const std::wstring& b){return _wcsicmp(a.c_str(),b.c_str())<0;});for(const auto& name:names)text+=L"  "+name+L"\r\n";
    text+=GetFileAttributesW((root+L"Mods\\loadorder.txt").c_str())!=INVALID_FILE_ATTRIBUTES?L"\r\nCustom order: Mods/loadorder.txt (see report below).\r\n":L"\r\nLoad order: alphabetical by ZIP filename (A to Z).\r\n";
    if(!count)text+=L"  No ZIP packages found.\r\n";
    text+=L"\r\nInstalled files are listed above. The last launcher report below\r\nshows what was validated/applied; a preview does not apply mods.\r\n\r\nLAST LAUNCHER REPORT\r\n";
    FILE* f=nullptr;
    if(_wfopen_s(&f,(root+L"JPOGMods-report.txt").c_str(),L"rb")==0&&f){
        char data[65537]{};int n=int(fread(data,1,65536,f));fclose(f);
        int start=n>=3&&(unsigned char)data[0]==0xef&&(unsigned char)data[1]==0xbb&&(unsigned char)data[2]==0xbf?3:0;
        int size=MultiByteToWideChar(CP_UTF8,0,data+start,n-start,nullptr,0);
        std::wstring report(size,L'\0');if(size)MultiByteToWideChar(CP_UTF8,0,data+start,n-start,&report[0],size);
        for(size_t i=0;i<report.size();++i){if(report[i]==L'\n'&&(i==0||report[i-1]!=L'\r'))text+=L'\r';text+=report[i];}
    }else text+=L"No report yet. Start the game with JPOG Mods - Original.\r\n";
    return text;
}
static std::wstring ReadDisabled(){
 FILE* f=nullptr;std::wstring result;
 if(_wfopen_s(&f,(root+L"Mods\\disabled.txt").c_str(),L"rb")==0&&f){char buffer[65536]{};int n=int(fread(buffer,1,sizeof(buffer),f));fclose(f);int start=n>=3&&(BYTE)buffer[0]==0xef&&(BYTE)buffer[1]==0xbb&&(BYTE)buffer[2]==0xbf?3:0;int length=MultiByteToWideChar(CP_UTF8,0,buffer+start,n-start,nullptr,0);result.resize(length);if(length)MultiByteToWideChar(CP_UTF8,0,buffer+start,n-start,&result[0],length);}
 return result;
}
static void LoadChoices(){
 packageNames.clear();if(!packageListEnabled||!modList)return;SendMessageW(modList,LB_RESETCONTENT,0,0);
 WIN32_FIND_DATAW entry{};HANDLE search=FindFirstFileW((root+L"Mods\\*.zip").c_str(),&entry);
 if(search!=INVALID_HANDLE_VALUE){do{if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))packageNames.push_back(entry.cFileName);}while(FindNextFileW(search,&entry));FindClose(search);}
 std::sort(packageNames.begin(),packageNames.end(),[](const std::wstring&a,const std::wstring&b){return _wcsicmp(a.c_str(),b.c_str())<0;});
 std::wstring disabled=L"\n"+ReadDisabled()+L"\n";disabled.erase(std::remove(disabled.begin(),disabled.end(),L'\r'),disabled.end());
 for(size_t i=0;i<packageNames.size();++i){SendMessageW(modList,LB_ADDSTRING,0,(LPARAM)packageNames[i].c_str());bool on=disabled.find(L"\n"+packageNames[i]+L"\n")==std::wstring::npos;SendMessageW(modList,LB_SETSEL,on,i);}
 SetWindowTextW(saveStatus,L"Click names to toggle. Selected = enabled; custom loadorder.txt still applies.");
}
static void SaveChoices(){
 std::wstring text;for(size_t i=0;i<packageNames.size();++i)if(SendMessageW(modList,LB_GETSEL,i,0)==0)text+=packageNames[i]+L"\r\n";
 int size=WideCharToMultiByte(CP_UTF8,0,text.c_str(),int(text.size()),nullptr,0,nullptr,nullptr);std::string data(size,'\0');if(size)WideCharToMultiByte(CP_UTF8,0,text.c_str(),int(text.size()),&data[0],size,nullptr,nullptr);
 std::wstring temp=root+L"Mods\\disabled.txt.new",destination=root+L"Mods\\disabled.txt";FILE* f=nullptr;bool okay=false;
 if(_wfopen_s(&f,temp.c_str(),L"wb")==0&&f){okay=fwrite(data.data(),1,data.size(),f)==data.size();if(fclose(f)!=0)okay=false;if(okay)okay=MoveFileExW(temp.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;}
 SetWindowTextW(saveStatus,okay?L"Saved for next launch. Exit JPOG and start through JPOG Mods to apply.":L"Could not save mod selection. Current game files were not changed.");
}
static void OpenOptions(){
 std::wstring command=L"\""+root+L"JPOGMods.exe\" configure";std::vector<wchar_t> args(command.begin(),command.end());args.push_back(0);STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
 if(CreateProcessW(nullptr,args.data(),nullptr,nullptr,FALSE,0,nullptr,root.c_str(),&startup,&process)){CloseHandle(process.hThread);CloseHandle(process.hProcess);}else MessageBoxW(panel,L"Could not open JPOGMods.exe configure.",L"Mod options",MB_OK|MB_ICONERROR);
}
static void Debug(const char* text){FILE* f=nullptr;if(_wfopen_s(&f,(root+L"JPOGModMenu.log").c_str(),L"a")==0&&f){fprintf(f,"%s\n",text);fclose(f);}}
static void GivePanelFocus(bool focus){
 auto controller=GetModuleHandleW(L"dinput8.dll");
 auto setFocus=controller?reinterpret_cast<void(__stdcall*)(BOOL)>(GetProcAddress(controller,"JPOGControllerSetUIFocus")):nullptr;
 if(setFocus)setFocus(focus?TRUE:FALSE);
}
// Return keyboard focus to the game window. SetForegroundWindow alone is often
// rejected by Windows' foreground lock, which left the toolbar visible but dead
// until the player clicked the game again.
static void FocusGame(){
    if(!owner)return;
    DWORD target=GetWindowThreadProcessId(owner,nullptr);
    DWORD current=GetCurrentThreadId();
    if(target&&target!=current){
        AttachThreadInput(current,target,TRUE);
        SetForegroundWindow(owner);SetActiveWindow(owner);SetFocus(owner);
        AttachThreadInput(current,target,FALSE);
    }else{
        SetForegroundWindow(owner);SetFocus(owner);
    }
}
static void ClosePanel(){
    opened=false;
    GivePanelFocus(false);
    if(panel)ShowWindow(panel,SW_HIDE);
    FocusGame();
}
static void Toggle(){if(!modBrowserEnabled)return;static DWORD lastToggle=0;DWORD now=GetTickCount();if(DWORD(now-lastToggle)<300)return;lastToggle=now;Debug("Toggle");opened=!opened;GivePanelFocus(opened);if(opened){SetWindowTextW(contents,Report().c_str());LoadChoices();PlacePanel();ApplyPanelShape();}ShowWindow(panel,opened?SW_SHOW:SW_HIDE);if(opened){SetForegroundWindow(panel);SetFocus(GetDlgItem(panel,206));}else FocusGame();}
static void PollPanelController(){
 using GetPad=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
 static GetPad getPad=nullptr;static bool tried=false,wasOpen=false;static ModMenuPadActions actions;
 if(!opened){wasOpen=false;return;}
 DWORD foregroundPID=0;GetWindowThreadProcessId(GetForegroundWindow(),&foregroundPID);if(foregroundPID!=GetCurrentProcessId())return;
 if(!tried){tried=true;wchar_t path[MAX_PATH];GetSystemDirectoryW(path,MAX_PATH);wcscat_s(path,L"\\xinput1_4.dll");HMODULE input=LoadLibraryW(path);if(input)getPad=reinterpret_cast<GetPad>(GetProcAddress(input,"XInputGetState"));}
 if(!getPad)return;XINPUT_STATE state{};bool found=false;
 int preferred=int(GetPrivateProfileIntW(L"Controller",L"ControllerIndex",-1,(root+L"JPOGController.ini").c_str()));
 for(int i=0;i<4;++i)if((preferred<0||preferred==i)&&getPad(DWORD(i),&state)==ERROR_SUCCESS){found=true;break;}
 if(!found){wasOpen=false;return;}if(!wasOpen){actions.Arm(state.Gamepad);wasOpen=true;SetFocus(GetDlgItem(panel,202));return;}
 auto action=actions.Update(state.Gamepad,GetTickCount());if(action.close){Toggle();return;}
 HWND focus=GetFocus();HWND controls[]={GetDlgItem(panel,202),GetDlgItem(panel,205),GetDlgItem(panel,207),pricingControl,modList,contents};
 int index=0;for(int i=0;i<6;++i)if(focus==controls[i])index=i;
 int direction=action.horizontal?action.horizontal:action.vertical;
 if(direction){
  bool handled=false;
  if(focus==modList&&action.vertical){int count=int(SendMessageW(modList,LB_GETCOUNT,0,0)),caret=int(SendMessageW(modList,LB_GETCARETINDEX,0,0));int next=caret+action.vertical;if(next>=0&&next<count){SendMessageW(modList,LB_SETCARETINDEX,next,FALSE);handled=true;}}
  if(!handled){index=(index+(direction>0?1:5))%6;SetFocus(controls[index]);focus=controls[index];}
 }
 if(action.activate){
  if(focus==modList){int caret=int(SendMessageW(modList,LB_GETCARETINDEX,0,0));if(caret>=0&&caret<int(packageNames.size()))SendMessageW(modList,LB_SETSEL,SendMessageW(modList,LB_GETSEL,caret,0)==0,caret);}
  else if(focus!=contents)SendMessageW(focus,BM_CLICK,0,0);
  Debug("Controller activated a configuration control");
 }
 if(action.scroll)SendMessageW(contents,EM_LINESCROLL,0,action.scroll);
}
static LRESULT DrawHUD(DRAWITEMSTRUCT* draw){
 HDC dc=draw->hDC;RECT r=draw->rcItem;FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
 wchar_t caption[80]{};GetWindowTextW(draw->hwndItem,caption,80);
 int index=draw->CtlID==203?(_wcsicmp(caption,L"RESUME")==0?1:0):draw->CtlID==204?2:3;
 if(auto icon=hudIcons[index]){
  float alpha=(draw->itemState&ODS_DISABLED)?.35f:(draw->itemState&ODS_SELECTED)?.75f:1.f;
  Gdiplus::ColorMatrix matrix={{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,alpha,0},{0,0,0,0,1}}};
  Gdiplus::ImageAttributes attributes;attributes.SetColorMatrix(&matrix);
  Gdiplus::Graphics graphics(dc);graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
  graphics.DrawImage(icon,Gdiplus::Rect(2,2,r.right-r.left-4,r.bottom-r.top-4),0,0,int(icon->GetWidth()),int(icon->GetHeight()),Gdiplus::UnitPixel,&attributes);
 }
 return TRUE;
}
static LRESULT CALLBACK Proc(HWND w,UINT m,WPARAM a,LPARAM b){
    if(m==WM_SETCURSOR&&w==button&&!opened){SetCursor(nullptr);return TRUE;}
    if(m==WM_ERASEBKGND&&w==button){RECT r{};GetClientRect(w,&r);FillRect((HDC)a,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));return 1;}
    if(m==WM_ERASEBKGND&&w==panel){RECT r{};GetClientRect(w,&r);FillRect((HDC)a,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));return 1;}
    if(m==WM_PAINT&&w==panel){
        PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT r{};GetClientRect(w,&r);
        FillRect(dc,&r,(HBRUSH)GetStockObject(BLACK_BRUSH));
        RECT header{0,0,r.right,44};HBRUSH bar=CreateSolidBrush(RGB(24,38,30));FillRect(dc,&header,bar);DeleteObject(bar);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(226,197,143));
        HGDIOBJ previous=SelectObject(dc,titleFont?titleFont:(HFONT)GetStockObject(DEFAULT_GUI_FONT));
        RECT text{14,8,r.right-60,38};DrawTextW(dc,L"MODS  \u2014  installed packages",-1,&text,DT_SINGLELINE|DT_VCENTER|DT_LEFT);
        SelectObject(dc,previous);
        SetTextColor(dc,RGB(180,196,185));
        RECT foot{r.left+14,r.bottom-2,r.right-14,r.bottom};
        HPEN edge=CreatePen(PS_SOLID,1,RGB(72,100,71));HGDIOBJ oldPen=SelectObject(dc,edge);
        MoveToEx(dc,14,43,nullptr);LineTo(dc,r.right-14,43);
        SelectObject(dc,oldPen);DeleteObject(edge);
        EndPaint(w,&ps);return 0;
    }
    if(m==WM_LBUTTONDOWN&&w==panel){
        POINT p{(short)LOWORD(b),(short)HIWORD(b)};
        if(p.y<44){ReleaseCapture();SendMessageW(w,WM_NCLBUTTONDOWN,HTCAPTION,0);return 0;}
    }
    if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN){
        HDC dc=(HDC)a;SetTextColor(dc,w==panel?RGB(196,209,197):RGB(226,231,220));
        SetBkColor(dc,RGB(18,26,21));return (LRESULT)panelBrush;
    }
    if(m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX){
        HDC dc=(HDC)a;SetTextColor(dc,RGB(214,226,206));SetBkColor(dc,RGB(11,17,13));return (LRESULT)fieldBrush;
    }
    if(m==WM_DRAWITEM){auto draw=reinterpret_cast<DRAWITEMSTRUCT*>(b);if(draw->CtlID>=201&&draw->CtlID<=204&&draw->CtlID!=202)return DrawHUD(draw);
        if(draw->CtlID>=202)return DrawFlat(draw);}
    if(m==WM_APP+1){Toggle();return 0;}
    if(m==WM_HOTKEY){Debug("Hotkey received");DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);if(pid==GetCurrentProcessId())Toggle();return 0;}
    if(m==WM_TIMER){Step();return 0;}
    if(m==WM_COMMAND){if(LOWORD(a)==201)Toggle();if(LOWORD(a)==202){SetWindowTextW(contents,Report().c_str());LoadChoices();}if(LOWORD(a)==205)SaveChoices();if(LOWORD(a)==207)OpenOptions();
        if(LOWORD(a)==209)Toggle();
        if(LOWORD(a)==208){bool enable=SendMessageW(pricingControl,BM_GETCHECK,0,0)==BST_CHECKED;bool saved=WritePrivateProfileStringW(L"TicketPricing",L"Enabled",enable?L"1":L"0",(root+L"JPOGTools.ini").c_str())!=0;SetWindowTextW(saveStatus,!saved?L"Could not save ticket-pricing option.":enable?L"Auto pricing on: follows this park's own attendance and rating.":L"Auto pricing off: admission stays under your control.");}
        if(requestTool&&(LOWORD(a)==203||LOWORD(a)==204)){requestTool(LOWORD(a)==203?1:2);ClosePanel();}return 0;}
    if(m==WM_CLOSE){ClosePanel();return 0;}
    return DefWindowProcW(w,m,a,b);
}
static BOOL CALLBACK FindOwner(HWND w,LPARAM){DWORD pid=0;GetWindowThreadProcessId(w,&pid);RECT r{};GetClientRect(w,&r);if(pid==GetCurrentProcessId()&&IsWindowVisible(w)&&r.right>600&&r.bottom>400){owner=w;return FALSE;}return TRUE;}
// Centre the overlay on the game's client area so it reads as part of the game
// rather than a separate desktop window.
static void PlacePanel(){
    if(!owner||!panel)return;
    RECT client{};if(!GetClientRect(owner,&client))return;
    POINT origin{0,0};ClientToScreen(owner,&origin);
    RECT bounds{};GetWindowRect(panel,&bounds);
    int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    int x=origin.x+(client.right-width)/2,y=origin.y+(client.bottom-height)/2;
    if(x<origin.x)x=origin.x;if(y<origin.y)y=origin.y;
    SetWindowPos(panel,HWND_TOPMOST,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
}
static void ApplyPanelShape(){
    if(!panel)return;
    RECT bounds{};GetWindowRect(panel,&bounds);
    int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
    HRGN region=CreateRoundRectRgn(0,0,w+1,h+1,14,14);
    if(region){SetWindowRgn(panel,region,TRUE);DeleteObject(region);}
}
static void Step(){
    if(!button){
        EnumWindows(FindOwner,0);if(!owner)return;
        wchar_t path[MAX_PATH]{};GetModuleFileNameW(instance,path,MAX_PATH);wchar_t* slash=wcsrchr(path,L'\\');if(slash)slash[1]=0;root=path;
        modBrowserEnabled=GetPrivateProfileIntW(L"Controller",L"ModBrowserEnabled",1,(root+L"JPOGController.ini").c_str())!=0;
        packageListEnabled=GetPrivateProfileIntW(L"Controller",L"ModPackagesEnabled",1,(root+L"JPOGController.ini").c_str())!=0;
        LoadHUDIcons();
        WNDCLASSW cls{};cls.style=CS_DROPSHADOW;cls.hInstance=instance;cls.lpfnWndProc=Proc;cls.lpszClassName=L"JPOGModMenu";cls.hCursor=LoadCursor(nullptr,IDC_ARROW);cls.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);RegisterClassW(&cls);
        uiState.Initialize(GetModuleHandleW(nullptr));
        button=CreateWindowExW(WS_EX_TOPMOST|WS_EX_LAYERED,cls.lpszClassName,L"Mods",WS_POPUP,0,0,168,54,nullptr,nullptr,instance,nullptr);
        SetLayeredWindowAttributes(button,RGB(0,0,0),255,LWA_COLORKEY);
        modsControl=CreateWindowW(L"BUTTON",L"MODS",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,0,0,52,52,button,(HMENU)201,instance,nullptr);
        // Borderless panel: it is drawn as an overlay over the game view and is
        // never shown with desktop window decoration.
        panelBrush=CreateSolidBrush(RGB(18,26,21));fieldBrush=CreateSolidBrush(RGB(11,17,13));
        uiFont=CreateFontW(-15,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        titleFont=CreateFontW(-20,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        panel=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW,cls.lpszClassName,L"JPOG Mods",WS_POPUP,100,100,760,640,nullptr,nullptr,instance,nullptr);
        ApplyPanelShape();
        HWND hint=CreateWindowW(L"STATIC",L"Tick the packages to load. Changes apply the next time the game starts.",WS_CHILD|WS_VISIBLE,14,52,700,20,panel,nullptr,instance,nullptr);
        HWND refresh=CreateWindowW(L"BUTTON",L"Refresh list",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,14,78,120,27,panel,(HMENU)202,instance,nullptr);
        HWND save=CreateWindowW(L"BUTTON",L"Save selection",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,144,78,130,27,panel,(HMENU)205,instance,nullptr);
        HWND options=CreateWindowW(L"BUTTON",L"Mod options...",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,284,78,140,27,panel,(HMENU)207,instance,nullptr);
        HWND close=CreateWindowW(L"BUTTON",L"X",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,720,9,26,26,panel,(HMENU)209,instance,nullptr);
        for(HWND control:{hint,refresh,save,options,close})SendMessageW(control,WM_SETFONT,(WPARAM)uiFont,TRUE);
        pauseControl=CreateWindowW(L"BUTTON",L"PAUSE",WS_CHILD|WS_VISIBLE|WS_DISABLED|BS_OWNERDRAW,110,0,52,52,button,(HMENU)203,instance,nullptr);
        undoControl=CreateWindowW(L"BUTTON",L"UNDO",WS_CHILD|WS_VISIBLE|WS_DISABLED|BS_OWNERDRAW,220,0,52,52,button,(HMENU)204,instance,nullptr);
        toolsStatus=CreateWindowW(L"STATIC",L"Tools not enabled",WS_CHILD|WS_VISIBLE,4,32,355,22,button,nullptr,instance,nullptr);
        pricingControl=CreateWindowW(L"BUTTON",L"Automatic admission pricing - follow the park's own attendance (experimental)",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,14,112,700,23,panel,(HMENU)208,instance,nullptr);
        SendMessageW(pricingControl,BM_SETCHECK,GetPrivateProfileIntW(L"TicketPricing",L"Enabled",0,(root+L"JPOGTools.ini").c_str())?BST_CHECKED:BST_UNCHECKED,0);
        saveStatus=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,14,136,700,20,panel,nullptr,instance,nullptr);
        modList=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_MULTIPLESEL|LBS_NOTIFY,14,160,716,120,panel,(HMENU)206,instance,nullptr);LoadChoices();
        contents=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_HSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,14,290,716,330,panel,nullptr,instance,nullptr);
        SetWindowTextW(contents,Report().c_str());
        for(HWND control:{pricingControl,saveStatus,modList,contents})SendMessageW(control,WM_SETFONT,(WPARAM)uiFont,TRUE);
        // The Legacy Dream has no ZIP mod loader, so its overlay shows only the
        // add-on settings and the report. Nothing in the panel pretends to load
        // packages there.
        if(!packageListEnabled){
            ShowWindow(refresh,SW_HIDE);ShowWindow(save,SW_HIDE);ShowWindow(modList,SW_HIDE);
            SetWindowTextW(hint,L"Add-ons for this install. No ZIP mods are loaded here.");
            MoveWindow(contents,14,160,716,456,TRUE);
        }
        threadID=GetCurrentThreadId();SetTimer(button,1,50,nullptr);
    }
    if(GetCurrentThreadId()!=threadID)return;
    PollPanelController();
    HMODULE tools=GetModuleHandleW(L"JPOGTools.dll");
    auto state=tools?reinterpret_cast<ToolsState>(GetProcAddress(tools,"JPOGToolsState")):nullptr;
    requestTool=tools?reinterpret_cast<ToolsRequest>(GetProcAddress(tools,"JPOGToolsRequest")):nullptr;
    int flags=state?state():0;
    EnableWindow(pauseControl,(flags&1)!=0);EnableWindow(undoControl,(flags&4)!=0);
    static int previousFlags=-1;if(previousFlags!=flags){SetWindowTextW(pauseControl,(flags&2)?L"RESUME":L"PAUSE");InvalidateRect(button,nullptr,TRUE);previousFlags=flags;}
    SetWindowTextW(toolsStatus,!(flags&8)?L"Tools unavailable":!(flags&1)?L"Start a park":(flags&4)?L"Undo ready | terrain is not restored":L"Undo unavailable");
    if(flags&1){auto clock=reinterpret_cast<ToolsState>(GetProcAddress(tools,"JPOGToolsTime"));if(clock){wchar_t message[220]{};swprintf_s(message,L"%.2f s | %s | Undo %s",clock()/1000.0,(flags&2)?L"Paused":L"Playing",(flags&4)?L"available":L"unavailable");SetWindowTextW(toolsStatus,message);}}
    DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);bool foreground=pid==GetCurrentProcessId()&&!IsIconic(owner);
    static bool hotkeyRegistered=false;
    if(modBrowserEnabled&&foreground&&!hotkeyRegistered)hotkeyRegistered=RegisterHotKey(button,1,MOD_NOREPEAT,VK_F8)!=0;
    if(!foreground&&hotkeyRegistered){UnregisterHotKey(button,1);hotkeyRegistered=false;}
    auto getPark=reinterpret_cast<void*(__stdcall*)()>(GetProcAddress(GetModuleHandleW(nullptr),"?GetParkManager@AParkManager@@SGPAV1@XZ"));
    bool inPark=getPark&&getPark();canConfigure=modBrowserEnabled&&(!inPark||uiState.IsPauseMenu());
    bool hasTools=(flags&8)!=0&&inPark;
    ShowWindow(modsControl,canConfigure?SW_SHOW:SW_HIDE);ShowWindow(pauseControl,hasTools?SW_SHOW:SW_HIDE);ShowWindow(undoControl,hasTools?SW_SHOW:SW_HIDE);ShowWindow(toolsStatus,SW_HIDE);
    int offset=canConfigure?56:0;MoveWindow(pauseControl,offset,0,52,52,FALSE);MoveWindow(undoControl,offset+56,0,52,52,FALSE);
    static bool previousConfigure=true,previousTools=false;if(previousConfigure!=canConfigure||previousTools!=hasTools){InvalidateRect(button,nullptr,TRUE);previousConfigure=canConfigure;previousTools=hasTools;}
    static bool first=true;RECT r{};GetWindowRect(owner,&r);int width=(canConfigure?56:0)+(hasTools?112:0);SetWindowPos(button,HWND_TOPMOST,r.right-width-20,r.top+145,width,54,SWP_NOACTIVATE);
    auto native=GetModuleHandleW(L"JPOGNativeHUD.dll");
    auto nativeReady=native?reinterpret_cast<BOOL(__stdcall*)()>(GetProcAddress(native,"JPOGNativeHUDReady")):nullptr;
    bool hideLegacy=GetPrivateProfileIntW(L"NativeHUD",L"HideLegacyToolbar",0,(root+L"JPOGTools.ini").c_str())!=0;
    // The toolbar must stay clickable after the overlay closes. Windows often
    // refuses SetForegroundWindow, so also keep it up briefly and whenever the
    // game window is the active window of our own process.
    static DWORD showUntil=0;
    if(!opened&&foreground)showUntil=GetTickCount()+1500;
    bool toolbar=!opened&&!(hideLegacy&&nativeReady&&nativeReady())&&(foreground||DWORD(GetTickCount())<showUntil)&&!IsIconic(owner);
    ShowWindow(button,toolbar?SW_SHOWNOACTIVATE:SW_HIDE);
    if(opened)ShowWindow(panel,SW_SHOWNOACTIVATE);
    GivePanelFocus(opened&&foreground);
    if(first){Debug("Step done");first=false;}
}
static DWORD WINAPI MenuThread(LPVOID){while(!button){Step();if(!button)Sleep(100);}Debug("Message loop entered");MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return 0;}
extern "C" __declspec(dllexport) void __stdcall JPOGModMenuTick(){static LONG started=0;if(InterlockedCompareExchange(&started,1,0)==0){HANDLE h=CreateThread(nullptr,0,MenuThread,nullptr,0,nullptr);if(h)CloseHandle(h);else InterlockedExchange(&started,0);}}
extern "C" __declspec(dllexport) void __stdcall JPOGModMenuKey(BOOL down){static LONG previous=0;LONG before=InterlockedExchange(&previous,down?1:0);if(down&&!before&&button)PostMessageW(button,WM_APP+1,0,0);}
extern "C" __declspec(dllexport) void __stdcall JPOGModMenuInputFocus(BOOL active){
    using Getter=void*(__stdcall*)();using Member=void*(__thiscall*)(void*);using Number=int(__thiscall*)(void*);
    using Visible=bool(__thiscall*)(void*);using SetVisible=void(__thiscall*)(void*,bool);using SetPosition=bool(__thiscall*)(void*,int,int);
    HMODULE game=GetModuleHandleW(nullptr),gui=GetModuleHandleW(L"TGuiInterface.dll");
    auto getGui=reinterpret_cast<Getter>(GetProcAddress(game,"?GetGUISystem@AGUISystem@@SGPAV1@XZ"));
    auto getScreen=reinterpret_cast<Member>(GetProcAddress(game,"?GetScreen@AGUISystem@@QBEPAVTGUIScreen@Toshi@@XZ"));
    auto getX=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionX@TGUIScreen@Toshi@@QBEHXZ"));
    auto getY=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionY@TGUIScreen@Toshi@@QBEHXZ"));
    auto getW=reinterpret_cast<Number>(GetProcAddress(gui,"?GetWidth@TGUIWidget@Toshi@@QBEHXZ"));
    auto getH=reinterpret_cast<Number>(GetProcAddress(gui,"?GetHeight@TGUIWidget@Toshi@@QBEHXZ"));
    auto isVisible=reinterpret_cast<Visible>(GetProcAddress(gui,"?IsPointerVisible@TGUIScreen@Toshi@@QBE_NXZ"));
    auto setVisible=reinterpret_cast<SetVisible>(GetProcAddress(gui,"?SetPointerVisible@TGUIScreen@Toshi@@QAEX_N@Z"));
    auto setPosition=reinterpret_cast<SetPosition>(GetProcAddress(gui,"?SetPointerPosition@TGUIScreen@Toshi@@QAE_NHH@Z"));
    if(!getGui||!getScreen||!getX||!getY||!getW||!getH||!isVisible||!setVisible||!setPosition||!owner)return;
    void* system=getGui();void* screen=system?getScreen(system):nullptr;if(!screen)return;
    RECT client{};GetClientRect(owner,&client);int w=getW(screen),h=getH(screen);if(w<=0||h<=0||client.right<=0||client.bottom<=0)return;
    static void* hiddenScreen=nullptr;static bool previousVisible=false;
    if(active){
        POINT pointer{MulDiv(getX(screen),client.right,w),MulDiv(getY(screen),client.bottom,h)};
        ClientToScreen(owner,&pointer);SetCursorPos(pointer.x,pointer.y);
        SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)));
        if(hiddenScreen!=screen){hiddenScreen=screen;previousVisible=isVisible(screen);}setVisible(screen,false);
        Debug("Menu pointer handoff: native cursor hidden, Windows pointer aligned");
    }else if(hiddenScreen==screen){
        POINT pointer{};if(GetCursorPos(&pointer)&&ScreenToClient(owner,&pointer))setPosition(screen,MulDiv(pointer.x,w,client.right),MulDiv(pointer.y,h,client.bottom));
        setVisible(screen,previousVisible);hiddenScreen=nullptr;Debug("Game pointer restored from menu pointer position");
    }else hiddenScreen=nullptr;
}
extern "C" __declspec(dllexport) BOOL __stdcall JPOGModMenuMovePointer(int dx,int dy){
    if(opened||!owner)return FALSE;
    using Getter=void*(__stdcall*)();using Member=void*(__thiscall*)(void*);using Number=int(__thiscall*)(void*);
    using Position=bool(__thiscall*)(void*,int,int);
    HMODULE game=GetModuleHandleW(nullptr),gui=GetModuleHandleW(L"TGuiInterface.dll");
    auto getGui=reinterpret_cast<Getter>(GetProcAddress(game,"?GetGUISystem@AGUISystem@@SGPAV1@XZ"));
    auto getScreen=reinterpret_cast<Member>(GetProcAddress(game,"?GetScreen@AGUISystem@@QBEPAVTGUIScreen@Toshi@@XZ"));
    auto getX=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionX@TGUIScreen@Toshi@@QBEHXZ"));
    auto getY=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionY@TGUIScreen@Toshi@@QBEHXZ"));
    auto getW=reinterpret_cast<Number>(GetProcAddress(gui,"?GetWidth@TGUIWidget@Toshi@@QBEHXZ"));
    auto getH=reinterpret_cast<Number>(GetProcAddress(gui,"?GetHeight@TGUIWidget@Toshi@@QBEHXZ"));
    auto setPosition=reinterpret_cast<Position>(GetProcAddress(gui,"?SetPointerPosition@TGUIScreen@Toshi@@QAE_NHH@Z"));
    if(!getGui||!getScreen||!getX||!getY||!getW||!getH||!setPosition)return FALSE;
    void* system=getGui();void* screen=system?getScreen(system):nullptr;if(!screen)return FALSE;
    int w=getW(screen),h=getH(screen);RECT client{};
    if(w<=0||h<=0||!GetClientRect(owner,&client)||client.right<=0||client.bottom<=0)return FALSE;
    int x=std::clamp(getX(screen)+MulDiv(dx,w,client.right),0,w-1);
    int y=std::clamp(getY(screen)+MulDiv(dy,h,client.bottom),0,h-1);
    setPosition(screen,x,y);
    static bool logged=false;if(!logged){Debug("Controller pointer movement delivered to native GUI");logged=true;}
    return TRUE;
}
extern "C" __declspec(dllexport) BOOL __stdcall JPOGModMenuMouse(BOOL down){
    static bool previous=false,consumed=false;
    bool rising=down&&!previous;previous=down!=FALSE;if(!down){consumed=false;return FALSE;}
    if(!rising)return consumed?TRUE:FALSE;
    if(!button||opened||!IsWindowVisible(button))return FALSE;
    POINT pointer{};bool nativePointer=false;
    using Getter=void*(__stdcall*)();using Member=void*(__thiscall*)(void*);using Number=int(__thiscall*)(void*);
    HMODULE game=GetModuleHandleW(nullptr),gui=GetModuleHandleW(L"TGuiInterface.dll");
    auto getGui=reinterpret_cast<Getter>(GetProcAddress(game,"?GetGUISystem@AGUISystem@@SGPAV1@XZ"));
    auto getScreen=reinterpret_cast<Member>(GetProcAddress(game,"?GetScreen@AGUISystem@@QBEPAVTGUIScreen@Toshi@@XZ"));
    auto getX=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionX@TGUIScreen@Toshi@@QBEHXZ"));
    auto getY=reinterpret_cast<Number>(GetProcAddress(gui,"?GetPointerPositionY@TGUIScreen@Toshi@@QBEHXZ"));
    auto getW=reinterpret_cast<Number>(GetProcAddress(gui,"?GetWidth@TGUIWidget@Toshi@@QBEHXZ"));
    auto getH=reinterpret_cast<Number>(GetProcAddress(gui,"?GetHeight@TGUIWidget@Toshi@@QBEHXZ"));
    if(getGui&&getScreen&&getX&&getY&&getW&&getH){void* system=getGui();void* screen=system?getScreen(system):nullptr;
        if(screen){RECT client{};GetClientRect(owner,&client);int w=getW(screen),h=getH(screen);
            if(w>0&&h>0){pointer.x=MulDiv(getX(screen),client.right,w);pointer.y=MulDiv(getY(screen),client.bottom,h);ClientToScreen(owner,&pointer);nativePointer=true;}}}
    POINT windowsPointer{};bool windowsPointerAvailable=GetCursorPos(&windowsPointer)!=FALSE;
    if(!nativePointer&&!windowsPointerAvailable)return FALSE;
    if(!nativePointer)pointer=windowsPointer;
    HWND controls[]={modsControl,pauseControl,undoControl};int commands[]={201,203,204};
    for(int i=0;i<3;++i){RECT bounds{};if(IsWindowVisible(controls[i])&&IsWindowEnabled(controls[i])&&GetWindowRect(controls[i],&bounds)&&PtInRect(&bounds,pointer)){PostMessageW(button,WM_COMMAND,commands[i],0);consumed=true;Debug("HUD mouse action routed from game input");return TRUE;}}
    return FALSE;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){instance=h;DisableThreadLibraryCalls(h);}return TRUE;}

















