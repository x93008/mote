#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include "frameless_tray_ui.hpp"
#include <mote/window.hpp>
#include <exception>

namespace frameless_tray { namespace {
constexpr UINT tray_msg=WM_APP+73, tray_id=73;
HWND hwnd; mote::Window* window; mote::Application* app; UINT taskbar_created;
NOTIFYICONDATAW nid{};
bool tray_added;
void add_icon() noexcept { nid.cbSize=sizeof(nid);nid.hWnd=hwnd;nid.uID=tray_id;nid.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;nid.uCallbackMessage=tray_msg;nid.hIcon=LoadIconW(nullptr,IDI_APPLICATION);lstrcpynW(nid.szTip,L"Mote — Quietly here",_countof(nid.szTip));tray_added=Shell_NotifyIconW(NIM_ADD,&nid)!=FALSE;if(tray_added){nid.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&nid);} }
void menu(POINT p) noexcept { HMENU m=CreatePopupMenu();AppendMenuW(m,MF_STRING,1,L"Show");AppendMenuW(m,MF_STRING,2,L"Hide");AppendMenuW(m,MF_SEPARATOR,0,nullptr);AppendMenuW(m,MF_STRING,3,L"Quit");SetForegroundWindow(hwnd);UINT cmd=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);PostMessageW(hwnd,WM_NULL,0,0);DestroyMenu(m);try{if(cmd==1)window->show();else if(cmd==2)window->hide();else if(cmd==3)app->quit();}catch(...){std::terminate();} }
 void round_window(HWND h) noexcept { RECT r{};if(!GetWindowRect(h,&r))return;const int width=r.right-r.left,height=r.bottom-r.top;if(width<=0||height<=0)return;HRGN region=CreateRoundRectRgn(0,0,width+1,height+1,32,32);if(region&&!SetWindowRgn(h,region,TRUE))DeleteObject(region); }
 bool has_round_window(HWND h) noexcept { RECT r{};if(!GetClientRect(h,&r))return false;HRGN region=CreateRectRgn(0,0,0,0);if(!region)return false;const int kind=GetWindowRgn(h,region);const bool valid=kind!=ERROR&&PtInRegion(region,0,0)==FALSE&&PtInRegion(region,(r.right-r.left)/2,(r.bottom-r.top)/2)!=FALSE;DeleteObject(region);return valid; }
 LRESULT CALLBACK subclass(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) noexcept { try { if(msg==taskbar_created){add_icon();return 0;} if(msg==WM_SIZE){round_window(h);} if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);paint(dc,r.right,r.bottom);EndPaint(h,&ps);return 0;} if(msg==WM_KEYDOWN&&wp==VK_ESCAPE){app->quit();return 0;} if(msg==WM_TIMER&&wp==74){KillTimer(h,74);const bool valid=has_round_window(h);window->hide();window->show();app->quit(valid?0:1);return 0;} if(msg==tray_msg){const UINT event=LOWORD(lp);if(event==NIN_SELECT||event==NIN_KEYSELECT){if(IsWindowVisible(h))window->hide();else window->show();}else if(event==WM_CONTEXTMENU){POINT p{GET_X_LPARAM(wp),GET_Y_LPARAM(wp)};menu(p);}return 0;} if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,subclass,1);return DefSubclassProc(h,msg,wp,lp);} }catch(...){app->quit(1);}return DefSubclassProc(h,msg,wp,lp); }
} bool install(mote::NativeHandle n,mote::Window&w,mote::Application&a){hwnd=static_cast<HWND>(std::get<mote::Win32Handle>(n).hwnd);window=&w;app=&a;taskbar_created=RegisterWindowMessageW(L"TaskbarCreated");if(!SetWindowSubclass(hwnd,subclass,1,0))return false;round_window(hwnd);add_icon();return tray_added;} bool available(){return tray_added;} void schedule_smoke(mote::Window&,mote::Application&){SetTimer(hwnd,74,120,nullptr);} void uninstall(){if(hwnd){KillTimer(hwnd,74);if(tray_added)Shell_NotifyIconW(NIM_DELETE,&nid);RemoveWindowSubclass(hwnd,subclass,1);SetWindowRgn(hwnd,nullptr,TRUE);}tray_added=false;hwnd=nullptr;window=nullptr;app=nullptr;} }
