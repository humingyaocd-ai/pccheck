#ifndef WIN_H
#define WIN_H

#include <stdint.h>
#include <stddef.h>

typedef uint16_t W;
typedef uint32_t U;
typedef int32_t I;
typedef uint64_t Q;
typedef uint16_t US;
typedef uint8_t B;
typedef uintptr_t UP;
typedef intptr_t IP;
typedef void *H;
typedef const W *S;
#if defined(__i386__)
#define CALLBACK __attribute__((stdcall))
#else
#define CALLBACK
#endif
typedef IP (CALLBACK *WndProc)(H,U,UP,IP);
typedef U (CALLBACK *ThreadProc)(void *);
#ifndef WIN
#define WIN extern CALLBACK
#endif
#define S_(x) ((const W *)L##x)
#define MUT_(x) ((W *)L##x)
#define HKLM ((H)(IP)(int32_t)0x80000002u)
#define HKCU ((H)(IP)(int32_t)0x80000001u)
#define BAD_HANDLE ((H)(IP)-1)
#define ENDOF(a) (sizeof(a)/sizeof((a)[0]))
#define OK 0
#define NO_MORE_ITEMS 259u
#define MORE_DATA 234u
#define NOT_FOUND 2u
#define INSUFFICIENT_BUFFER 122u
#define BUFFER_OVERFLOW 111u
#define NO_DATA 232u
#define ACCESS_DENIED 5u
#define ERROR_CANCELLED 1223u
#define RRF_SZ 2u
#define RRF_DWORD 16u
#define RRF_EXPAND_SZ 4u
#define RRF_NOEXPAND 0x10000000u
#define KEY_READ 0x20019u
#define WOW64_64KEY 0x100u
#define WOW64_32KEY 0x200u
#define HEAP_ZERO 8u
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_TABSTOP 0x00010000u
#define WS_CLIPCHILDREN 0x02000000u
#define WS_OVERLAPPEDWINDOW 0x00cf0000u
#define WS_EX_CLIENTEDGE 0x00000200u
#define BS_PUSHBUTTON 0u
#define BS_DEFPUSHBUTTON 1u
#define ES_AUTOHSCROLL 0x0080u
#define ES_MULTILINE 0x0004u
#define ES_READONLY 0x0800u
#define ES_NOHIDESEL 0x0100u
#define ES_AUTOVSCROLL 0x0040u
#define ES_WANTRETURN 0x1000u
#define WS_VSCROLL 0x00200000u
#define CW_USEDEFAULT ((I)0x80000000u)
#define SW_SHOW 5
#define WM_SIZE 0x0005
#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_CLOSE 0x0010
#define WM_DPICHANGED 0x02e0
#define WM_LBUTTONDBLCLK 0x0203
#define WM_GETMINMAXINFO 0x0024
#define WM_COMMAND 0x0111
#define WM_NOTIFY 0x004e
#define WM_SETFONT 0x0030
#define WM_SETREDRAW 0x000b
#define WM_APP 0x8000
#define EM_GETSEL 0x00b0
#define EM_SETSEL 0x00b1
#define EM_SCROLLCARET 0x00b7
#define EM_SETLIMITTEXT 0x00c5
#define CB_ADDSTRING 0x0143
#define CB_GETCURSEL 0x0147
#define CB_SETCURSEL 0x014e
#define CBS_DROPDOWNLIST 0x0003u
#define CBN_SELCHANGE 1u
#define SS_CENTER 1u
#define ES_NUMBER 0x2000u
#define LBS_NOTIFY 1u
#define LBS_SORT 2u
#define LBS_MULTIPLESEL 8u
#define LBS_NOINTEGRALHEIGHT 0x0100u
#define LB_GETSEL 0x0187u
#define LB_SETSEL 0x0185u
#define BM_GETCHECK 0x00f0u
#define BS_AUTOCHECKBOX 3u
#define NM_DBLCLK (-3)
#define LB_ADDSTRING 0x0180u
#define LB_RESETCONTENT 0x0184u
#define LB_SETCURSEL 0x0186u
#define LB_GETCURSEL 0x0188u
#define LB_GETTEXT 0x0189u
#define LBN_DBLCLK 2u
#define VK_ESCAPE 27u
#define VK_RETURN 13u
#define VK_CONTROL 17u
#define VK_F3 0x72u
#define VK_F5 0x74u
#define WM_KEYDOWN 0x0100u
#define WM_TIMER 0x0113u
#define WM_CONTEXTMENU 0x007bu
#define MB_OK 0u
#define MB_ICONERROR 0x10u
#define COLOR_WINDOW 5
#define DEFAULT_GUI_FONT 17
#define IDC_ARROW 32512
#define ICC_LISTVIEW_CLASSES 1u
#define ICC_TAB_CLASSES 8u
#define LVS_REPORT 1u
#define LVS_SINGLESEL 4u
#define LVS_SHOWSELALWAYS 8u
#define LVS_OWNERDATA 0x1000u
#define LVS_EX_FULLROWSELECT 0x20u
#define LVS_EX_GRIDLINES 1u
#define LVS_EX_INFOTIP 0x400u
#define LVS_EX_DOUBLEBUFFER 0x00010000u
#define LVM_FIRST 0x1000
#define LVM_GETITEMCOUNT (LVM_FIRST+4)
#define LVM_DELETEALLITEMS (LVM_FIRST+9)
#define LVM_GETNEXTITEM (LVM_FIRST+12)
#define LVM_ENSUREVISIBLE (LVM_FIRST+19)
#define LVM_REDRAWITEMS (LVM_FIRST+21)
#define LVM_DELETECOLUMN (LVM_FIRST+28)
#define LVM_SETCOLUMNWIDTH (LVM_FIRST+30)
#define LVM_GETHEADER (LVM_FIRST+31)
#define LVM_SETITEMSTATE (LVM_FIRST+43)
#define LVM_SETITEMCOUNT (LVM_FIRST+47)
#define LVM_SETEXTENDEDLISTVIEWSTYLE (LVM_FIRST+54)
#define LVM_GETITEMW (LVM_FIRST+75)
#define LVIF_PARAM 4u
#define LVM_INSERTITEMW (LVM_FIRST+77)
#define LVM_SETCOLUMNW (LVM_FIRST+96)
#define LVM_INSERTCOLUMNW (LVM_FIRST+97)
#define LVM_SETITEMTEXTW (LVM_FIRST+116)
#define LVIF_TEXT 1u
#define LVNI_SELECTED 2u
#define LVIS_SELECTED 2u
#define LVIS_FOCUSED 1u
#define LVSICF_NOINVALIDATEALL 1u
#define LVSICF_NOSCROLL 2u
#define LVSCW_AUTOSIZE (-1)
#define LVSCW_AUTOSIZE_USEHEADER (-2)
#define LVCF_FMT 1u
#define LVCF_WIDTH 2u
#define LVCF_TEXT 4u
#define LVCF_SUBITEM 8u
#define LVN_ITEMCHANGED (-101)
#define LVN_COLUMNCLICK (-108)
#define LVN_GETDISPINFOW (-177)
#define NM_RCLICK (-5)
#define HDM_GETITEMCOUNT 0x1200u
#define TCM_GETCURSEL (0x1300+11)
#define TCM_SETCURSEL (0x1300+12)
#define TCM_INSERTITEMW (0x1300+62)
#define TCIF_TEXT 1u
#define TCN_SELCHANGE (-551)
#define GENERIC_WRITE 0x40000000u
#define CREATE_NEW 1u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400u
#define FILE_ATTRIBUTE_OFFLINE 0x1000u
#define FILE_ATTRIBUTE_RECALL_ON_OPEN 0x40000u
#define FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS 0x400000u
#define INVALID_ATTRIBUTES 0xffffffffu
#define DRIVE_REMOVABLE 2u
#define DRIVE_FIXED 3u
#define ERROR_FILE_EXISTS 80u
#define ERROR_ALREADY_EXISTS 183u
#define AF_UNSPEC 0u
#define AF_INET 2u
#define AF_INET6 23u
#define GAA_FLAGS (2u|4u|0x10u|0x80u|0x100u)

typedef struct { I x,y; } POINT;
typedef struct { I left,top,right,bottom; } RECT;
typedef struct { U size; RECT monitor,work; U flags; } MONITOR_INFO;
typedef struct { H hwnd; U message; UP wParam; IP lParam; U time; POINT pt; U privatePart; } MSG;
typedef struct {
    U cbSize,style; WndProc proc; I cbClsExtra,cbWndExtra; H instance,icon,cursor,background;
    S menuName, className; H smallIcon;
} WNDCLASSEXW;
typedef struct { POINT reserved,maxSize,maxPosition,minTrack,maxTrack; } MINMAXINFO;
typedef struct { H sender; UP id; U code; } NMHDR;
typedef struct { NMHDR header; I item,sub; } NMITEM;
typedef struct { U size, flags; } ICC;
typedef struct { U mask,state,stateMask; W *text; I maxText,image; IP param; } TCITEMW;
typedef struct {
    U mask; I item,sub; U state,stateMask; W *text; I maxText,image; IP param;
    I indent,group; U cColumns; U *columns; I *formats; I groupIndex;
} LVITEMW;
typedef struct { NMHDR hdr; LVITEMW item; } NMLVDISPINFOW;
typedef struct { U mask; I fmt,width; W *text; I textMax,sub,image,order,minWidth,defaultWidth,idealWidth; } LVCOLUMNW;
typedef struct { U type,state,accepted,exitCode,specific,checkpoint,waitHint; } SERVICE_STATUS;
typedef struct { SERVICE_STATUS base; U pid,flags; } SERVICE_PROCESS_STATUS;
typedef struct { W *name,*display; SERVICE_PROCESS_STATUS process; } SERVICE_ENTRY;
typedef struct {
    U size,usage,pid; UP defaultHeap; U module,threads,parent; I priority; U flags; W executable[260];
} PROCESS_ENTRY;
typedef struct { U length,load; Q totalPhys,availPhys,totalPage,availPage,totalVirtual,availVirtual,extended; } MEMSTAT;
typedef struct { US arch,reserved; U pageSize; H minAddr,maxAddr; UP mask; U processors,processorType,granularity; US level,revision; } SYSINFO;
typedef struct { US year,month,weekday,day,hour,minute,second,millisecond; } STIME;
typedef struct { U low,high; } FILETIME;
typedef struct { U attrs; FILETIME create,access,write; U high,low,reserved0,reserved1; W name[260],shortName[14]; } FIND_DATA;
typedef struct { U size,major,minor,build,platform; W servicePack[128]; US spMajor,spMinor,suite; B productType,reserved; } RTLVER;
typedef struct { U d1; US d2,d3; B d4[8]; } GUID;
typedef struct { US type,r1,r2,r3; union { Q number; void *ptr; struct { void *a,*b; } rec; } value; } VARIANT;
typedef IP (CALLBACK *SubclassProc)(H,U,UP,IP,UP,UP);
typedef struct {
    I height,width,escapement,orientation,weight;
    B italic,underline,strikeOut,charset,outPrecision,clipPrecision,quality,pitch;
    W face[32];
} LOGFONT;
typedef struct {
    U size;
    I border,scrollW,scrollH,captionW,captionH;
    LOGFONT caption;
    I smallW,smallH;
    LOGFONT small;
    I menuW,menuH;
    LOGFONT menu,status,message;
    I padded;
} NONCLIENT_METRICS;
_Static_assert(sizeof(LOGFONT)==92 && sizeof(NONCLIENT_METRICS)==504,"Windows font layout");
typedef struct { U length; void *security; I inherit; } SECURITY_ATTRS;
typedef struct {
    U size; W *reserved,*desktop,*title; U x,y,width,height,charsX,charsY,fill,flags;
    US show,reservedBytes; B *extra; H input,output,error;
} STARTUP_INFO;
typedef struct { H process, thread; U pid, tid; } PROCESS_INFO;
typedef struct { unsigned char *address; I length; } SOCKADDRREF;

typedef struct ADR ADR;
struct ADR { Q aligned; ADR *next; SOCKADDRREF socket; };
typedef struct UNI UNI;
struct UNI {
    Q aligned; UNI *next; SOCKADDRREF socket;
    U prefixOrigin,suffixOrigin,dad,valid,preferred,lease;
    B prefix;
};
typedef struct ADAPTER ADAPTER;
struct ADAPTER {
    U length,index; ADAPTER *next; char *id; UNI *unicast; ADR *anycast,*multicast,*dns;
    W *dnsSuffix,*description,*friendlyName; B hardwareAddress[8];
    U hardwareLength,flags,mtu,ifType,opStatus,index6,zone[16]; ADR *prefix;
    Q transmitSpeed,receiveSpeed; ADR *wins,*gateways;
};
_Static_assert(sizeof(W)==2 && sizeof(RTLVER)==284 && sizeof(FIND_DATA)==592, "Native layout");
#if defined(__i386__)
_Static_assert(sizeof(void*)==4 && sizeof(VARIANT)==16, "Windows x86");
_Static_assert(offsetof(ADAPTER,gateways)==164 && offsetof(UNI,prefix)==44, "IP Helper layout");
_Static_assert(sizeof(WNDCLASSEXW)==48 && sizeof(LVITEMW)==60, "Native window layout");
_Static_assert(sizeof(MSG)==32 && sizeof(SYSINFO)==36, "Native kernel layout");
_Static_assert(sizeof(PROCESS_ENTRY)==556 && sizeof(SERVICE_ENTRY)==44, "Process/service layout");
_Static_assert(sizeof(STARTUP_INFO)==68 && sizeof(SECURITY_ATTRS)==12, "Process startup layout");
#else
_Static_assert(sizeof(void*)==8 && sizeof(VARIANT)==24, "Windows x64");
_Static_assert(offsetof(ADAPTER,gateways)==208 && offsetof(UNI,prefix)==56, "IP Helper layout");
_Static_assert(sizeof(WNDCLASSEXW)==80 && sizeof(LVITEMW)==88, "Native window layout");
_Static_assert(sizeof(MSG)==48 && sizeof(SYSINFO)==48, "Native kernel layout");
_Static_assert(sizeof(PROCESS_ENTRY)==568 && sizeof(SERVICE_ENTRY)==56, "Process/service layout");
_Static_assert(sizeof(STARTUP_INFO)==104 && sizeof(SECURITY_ATTRS)==24, "Process startup layout");
#endif

WIN H GetModuleHandleW(S);
WIN void *GetProcAddress(H,const char*);
WIN S GetCommandLineW(void);
WIN H GetStdHandle(U);
WIN I WriteConsoleW(H,const void*,U,U*,void*);
WIN I WideCharToMultiByte(U,U,S,I,char*,I,const char*,I*);
WIN U GetModuleFileNameW(H,W*,U);
WIN U GetComputerNameW(W*,U*);
WIN U GetWindowsDirectoryW(W*,U);
WIN U GetSystemDirectoryW(W*,U);
WIN U GetEnvironmentVariableW(S,W*,U);
WIN U ExpandEnvironmentStringsW(S,W*,U);
WIN I CompareStringOrdinal(S,I,S,I,I);
WIN void SetLastError(U);
WIN void GetNativeSystemInfo(SYSINFO*);
WIN I GlobalMemoryStatusEx(MEMSTAT*);
WIN U GetLogicalDrives(void);
WIN H CreateToolhelp32Snapshot(U,U);
WIN I Process32FirstW(H,PROCESS_ENTRY*);
WIN I Process32NextW(H,PROCESS_ENTRY*);
WIN H OpenProcess(U,I,U);
WIN I GetProcessTimes(H,FILETIME*,FILETIME*,FILETIME*,FILETIME*);
WIN U WaitForSingleObject(H,U);
WIN U QueryDosDeviceW(S,W*,U);
WIN U GetDriveTypeW(S);
WIN I GetDiskFreeSpaceExW(S,Q*,Q*,Q*);
WIN void GetSystemTime(STIME*);
WIN I SystemTimeToTzSpecificLocalTimeEx(const void*,const STIME*,STIME*);
WIN I SystemTimeToTzSpecificLocalTime(const void*,const STIME*,STIME*);
WIN I SystemTimeToFileTime(const STIME*,FILETIME*);
WIN I FileTimeToSystemTime(const FILETIME*,STIME*);
WIN Q GetTickCount64(void);
WIN U GetCurrentProcessId(void);
WIN U GetFileType(H);
WIN I CryptAcquireContextW(UP*,S,S,U,U);
WIN I CryptCreateHash(UP,U,UP,U,UP*);
WIN I CryptHashData(UP,const B*,U,U);
WIN I CryptGetHashParam(UP,U,B*,U*,U);
WIN I CryptDestroyHash(UP);
WIN I CryptReleaseContext(UP,U);
WIN U GetLastError(void);
WIN U GetFileAttributesW(S);
WIN H FindFirstFileW(S,FIND_DATA*);
WIN I FindNextFileW(H,FIND_DATA*);
WIN I FindClose(H);
WIN H GetProcessHeap(void);
WIN void *HeapAlloc(H,U,size_t);
WIN void *HeapReAlloc(H,U,void*,size_t);
WIN I HeapFree(H,U,void*);
WIN H CreateThread(void*,size_t,ThreadProc,void*,U,U*);
WIN I CreatePipe(H*,H*,SECURITY_ATTRS*,U);
WIN I SetHandleInformation(H,U,U);
WIN I CreateProcessW(S,W*,void*,void*,I,U,void*,S,STARTUP_INFO*,PROCESS_INFO*);
WIN I PeekNamedPipe(H,void*,U,U*,U*,U*);
WIN I MultiByteToWideChar(U,U,const char*,I,W*,I);
WIN I ReadConsoleW(H,W*,U,U*,void*);
WIN I ReadFile(H,void*,U,U*,void*);
WIN I GetExitCodeProcess(H,U*);
WIN I TerminateProcess(H,U);
WIN I CloseHandle(H);
WIN I SetFileInformationByHandle(H,U,void*,U);
WIN B SystemFunction036(void*,U);
WIN U GetFinalPathNameByHandleW(H,W*,U,U);
WIN H GetCurrentThread(void);
WIN I SetThreadPriority(H,I);
WIN void Sleep(U);
WIN H CreatePopupMenu(void);
WIN I AppendMenuW(H,U,UP,S);
WIN I TrackPopupMenu(H,U,I,I,I,H,const RECT*);
WIN I DestroyMenu(H);
WIN I GetWindowRect(H,RECT*);
WIN H CreateFileW(S,U,U,void*,U,U,H);
WIN I WriteFile(H,const void*,U,U*,void*);
WIN I SetFilePointerEx(H,int64_t,int64_t*,U);
WIN I FlushFileBuffers(H);
WIN void ExitProcess(U) __attribute__((noreturn));
WIN H GlobalAlloc(U,size_t);
WIN H GlobalFree(H);
WIN void *GlobalLock(H);
WIN I GlobalUnlock(H);

WIN H OpenSCManagerW(S,S,U);
WIN I CloseServiceHandle(H);
WIN I EnumServicesStatusExW(H,U,U,U,B*,U,U*,U*,U*,S);
WIN I RegOpenKeyExW(H,S,U,U,H*);
WIN I RegCloseKey(H);
WIN I RegGetValueW(H,S,S,U,U*,void*,U*);
WIN I RegEnumKeyExW(H,U,W*,U*,U*,W*,U*,void*);
WIN I RtlGetVersion(RTLVER*);

WIN U GetExtendedTcpTable(void*,U*,I,U,U,U);
WIN U GetExtendedUdpTable(void*,U*,I,U,U,U);
WIN U GetAdaptersAddresses(U,U,void*,ADAPTER*,U*);
WIN I CoInitializeEx(void*,U);
WIN void CoUninitialize(void);
WIN I CoInitializeSecurity(void*,I,void*,void*,U,U,void*,U,void*);
WIN I CoCreateInstance(const GUID*,void*,U,const GUID*,void**);
WIN I CoSetProxyBlanket(void*,U,U,W*,U,U,void*,U);
WIN void CoTaskMemFree(void*);
WIN W *SysAllocString(S);
WIN void SysFreeString(W*);
WIN I VariantClear(VARIANT*);

WIN US RegisterClassExW(const WNDCLASSEXW*);
WIN H LoadCursorW(H,S);
WIN H LoadImageW(H,S,U,I,I,U);
WIN I GetSystemMetrics(I);
WIN H MonitorFromWindow(H,U);
WIN I GetMonitorInfoW(H,MONITOR_INFO*);
WIN I SystemParametersInfoW(U,U,void*,U);
WIN H CreateWindowExW(U,S,S,U,I,I,I,I,H,H,H,void*);
WIN IP DefWindowProcW(H,U,UP,IP);
WIN I ShowWindow(H,I);
WIN I UpdateWindow(H);
WIN I GetMessageW(MSG*,H,U,U);
WIN I TranslateMessage(const MSG*);
WIN IP DispatchMessageW(const MSG*);
WIN void PostQuitMessage(I);
WIN I PostMessageW(H,U,UP,IP);
WIN I MoveWindow(H,I,I,I,I,I);
WIN IP SendMessageW(H,U,UP,IP);
WIN I SetWindowTextW(H,S);
WIN I GetWindowTextW(H,W*,I);
WIN I GetWindowTextLengthW(H);
WIN I GetClientRect(H,RECT*);
WIN I EnableWindow(H,I);
WIN I DestroyWindow(H);
WIN I InvalidateRect(H,const RECT*,I);
WIN I MessageBoxW(H,S,S,U);
WIN I IsDialogMessageW(H,MSG*);
WIN I GetKeyState(I);
WIN I GetCursorPos(POINT*);
WIN H GetFocus(void);
WIN H SetFocus(H);
WIN U RegisterClipboardFormatW(S);
WIN I OpenClipboard(H);
WIN I CloseClipboard(void);
WIN I EmptyClipboard(void);
WIN H SetClipboardData(U,H);
WIN H GetStockObject(I);
WIN H CreateFontIndirectW(const LOGFONT*);
WIN I DeleteObject(H);
WIN I InitCommonControlsEx(const ICC*);
WIN I SetWindowSubclass(H,SubclassProc,UP,UP);
WIN IP DefSubclassProc(H,U,UP,IP);
WIN I SHCreateItemFromParsingName(S,void*,const GUID*,void**);
WIN I SHParseDisplayName(S,void*,void**,U,U*);
WIN I SHOpenFolderAndSelectItems(const void*,U,const void*,U);
WIN H ShellExecuteW(H,S,S,S,S,I);
#endif
