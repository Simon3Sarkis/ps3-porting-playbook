// Windows' own view of a folder, the one that Explorer shows (IExplorerBrowser), in a window of ours: for the pictures of a guide. explorer_pictures.py compiles it and starts it on a desktop that nobody sees; Explorer itself is not started,
// because it would open its window on the desktop of whoever sits at the PC. Nothing in Windows is changed.
//   explorer_view FOLDER WIDTH HEIGHT                    the folder, columns name, type, size
//   ... --no-types           without the column of the types: some are named after programs that are installed for all users of this PC
//   explorer_view FOLDER WIDTH HEIGHT --menu FILE        and the menu of the right mouse button for this file, with Windows' own entries only: what other programs have added on this PC does not belong into a guide
//   explorer_view FOLDER WIDTH HEIGHT --do VERB FILE [TEXT]     and what an entry of that menu opens ("extract"): TEXT is typed into its field
// Prints "ready" when the picture can be taken. Ends when it is ended.
#include <windows.h>
#include <windowsx.h>
#include <cstdio>
#include <string>
#include <vector>
#include <propkey.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")
using Microsoft::WRL::ComPtr;
static ComPtr<IExplorerBrowser> browser; static ComPtr<IContextMenu> menu; static ComPtr<IContextMenu2> menu2; static ComPtr<IContextMenu3> menu3; static std::wstring folder, file, verb, text; static bool types = true;
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (LRESULT r = 0; menu3 && SUCCEEDED(menu3->HandleMenuMsg2(m, a, b, &r)) && (m == WM_INITMENUPOPUP || m == WM_DRAWITEM || m == WM_MEASUREITEM || m == WM_MENUCHAR)) return r; if (menu2 && (m == WM_INITMENUPOPUP || m == WM_DRAWITEM || m == WM_MEASUREITEM) && SUCCEEDED(menu2->HandleMenuMsg(m, a, b))) return m == WM_INITMENUPOPUP ? 0 : TRUE;
    if (m == WM_SIZE && browser) { RECT r; GetClientRect(w, &r); browser->SetRect(nullptr, r); } if (m == WM_DESTROY) PostQuitMessage(0); return DefWindowProcW(w, m, a, b);
}
static void pump(DWORD ms) { for (const DWORD t = GetTickCount(); GetTickCount() - t < ms;) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(10); } }
static void ready() { puts("ready"); fflush(stdout); }
// This program alone sees Windows as it is after a fresh installation: another "current user", a hive in a file of our own (RegLoadAppKey), which nobody else can see. So the icons and names of files are not those of the programs that are installed here,
// and endings like .exe are shown. The registry of this PC is not changed
static void as_new(const std::wstring& hive) {
    HKEY u; if (RegLoadAppKeyW(hive.c_str(), &u, KEY_ALL_ACCESS, 0, 0)) { puts("the user's own settings are seen"); return; } HKEY k; const DWORD no = 0, yes = 1;
    if (!RegCreateKeyExW(u, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &k, nullptr)) { RegSetValueExW(k, L"HideFileExt", 0, REG_DWORD, (const BYTE*)&no, 4); RegSetValueExW(k, L"ShowInfoTip", 0, REG_DWORD, (const BYTE*)&no, 4); RegSetValueExW(k, L"Hidden", 0, REG_DWORD, (const BYTE*)&yes, 4); RegCloseKey(k); }
    if (RegOverridePredefKey(HKEY_CURRENT_USER, u)) puts("not as new");
}
int wmain(int n, wchar_t** a) {
    { wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); as_new(std::wstring(me) + L"." + std::to_wstring(GetCurrentProcessId()) + L".hive"); }
    if (n < 4) return 2; folder = a[1]; for (int i = 4; i < n; i++) if (std::wstring x = a[i]; x == L"--menu" && i + 1 < n) file = a[++i]; else if (x == L"--no-types") types = false; else if (x == L"--do" && i + 2 < n) { verb = a[++i]; file = a[++i]; if (i + 1 < n) text = a[++i]; }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); (void)OleInitialize(nullptr); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"GuidePicture"; c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassW(&c);
    HWND w = CreateWindowExW(0, c.lpszClassName, PathFindFileNameW(folder.c_str()), WS_OVERLAPPEDWINDOW, 80, 80, _wtoi(a[2]), _wtoi(a[3]), nullptr, nullptr, c.hInstance, nullptr); SHFILEINFOW s{}; if (SHGetFileInfoW(folder.c_str(), 0, &s, sizeof s, SHGFI_ICON | SHGFI_SMALLICON)) SendMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)s.hIcon); ShowWindow(w, SW_SHOW);
    PIDLIST_ABSOLUTE id = nullptr; RECT r; GetClientRect(w, &r); FOLDERSETTINGS f{ FVM_DETAILS, FWF_NOWEBVIEW | FWF_SHOWSELALWAYS | FWF_FULLROWSELECT }; if (FAILED(CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&browser))) || FAILED(browser->Initialize(w, &r, &f)) || FAILED(SHParseDisplayName(folder.c_str(), nullptr, &id, 0, nullptr))) { puts("no view"); return 1; }
    browser->SetOptions(EBO_NOTRAVELLOG | EBO_NOWRAPPERWINDOW | EBO_NOBORDER); if (FAILED(browser->BrowseToIDList(id, SBSP_ABSOLUTE))) { puts("not shown"); return 1; } pump(1500);
    ComPtr<IFolderView2> v; if (FAILED(browser->GetCurrentView(IID_PPV_ARGS(&v)))) { puts("no list"); return 1; } v->SetViewModeAndIconSize(FVM_DETAILS, 16); const UINT dpi = GetDpiForWindow(w);
    if (ComPtr<IColumnManager> k; SUCCEEDED(v.As(&k))) { const PROPERTYKEY cols[] = { PKEY_ItemNameDisplay, PKEY_ItemTypeText, PKEY_Size }; k->SetColumns(cols, 3); if (!types) { const PROPERTYKEY two[] = { PKEY_ItemNameDisplay, PKEY_Size }; k->SetColumns(two, 2); } const UINT wide[] = { 325, 180, 80 }; for (int i = 0; i < 3; i++) { CM_COLUMNINFO q{ sizeof q, CM_MASK_WIDTH }; q.uWidth = wide[i] * dpi / 96; k->SetColumnInfo(cols[i], &q); } }
    SORTCOLUMN by{ PKEY_ItemNameDisplay, SORT_ASCENDING }; v->SetSortColumns(&by, 1); v->SetGroupBy(PKEY_Null, TRUE); pump(1200);
    v->SetGroupBy(PKEY_ItemNameDisplay, TRUE); pump(500); v->SetGroupBy(PKEY_Null, TRUE); v->SetSortColumns(&by, 1); pump(700);      // Windows groups some folders by date from the start; "none" is only heard after another choice
    if (file.empty()) { ready(); pump(600000); return 0; }
    PIDLIST_ABSOLUTE one = nullptr; ComPtr<IShellFolder> parent; PCUITEMID_CHILD child = nullptr; if (FAILED(SHParseDisplayName((folder + L"\\" + file).c_str(), nullptr, &one, 0, nullptr)) || FAILED(SHBindToParent(one, IID_PPV_ARGS(&parent), &child))) { puts("no file"); return 1; } int count = 0, at = 0; v->ItemCount(SVGIO_ALLVIEW, &count); for (int i = 0; i < count; i++) if (ComPtr<IShellItem> x; SUCCEEDED(v->GetItem(i, IID_PPV_ARGS(&x)))) if (PWSTR t; SUCCEEDED(x->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &t))) { if (!_wcsicmp(t, file.c_str())) at = i; CoTaskMemFree(t); }
    v->SelectItem(at, SVSI_SELECT | SVSI_FOCUSED | SVSI_DESELECTOTHERS); pump(400); wchar_t type[128] = L""; DWORD z = sizeof type; RegGetValueW(HKEY_CLASSES_ROOT, PathFindExtensionW(file.c_str()), nullptr, RRF_RT_REG_SZ, nullptr, type, &z); HKEY keys[2] = {}; UINT many = 0; if (!RegOpenKeyExW(HKEY_CLASSES_ROOT, L"CompressedFolder", 0, KEY_READ, &keys[0])) many = 1;
    DEFCONTEXTMENU d{}; d.hwnd = w; d.pidlFolder = nullptr; d.psf = parent.Get(); d.cidl = 1; d.apidl = &child; d.cKeys = many; d.aKeys = keys; if (FAILED(SHCreateDefaultContextMenu(&d, IID_PPV_ARGS(&menu)))) { puts("no menu"); return 1; } menu.As(&menu2); menu.As(&menu3); HMENU h = CreatePopupMenu(); if (FAILED(menu->QueryContextMenu(h, 0, 1, 0x7FFF, CMF_NORMAL))) { puts("menu is empty"); return 1; }
    std::vector<std::string> names; int found = -1; for (int i = 0; i < GetMenuItemCount(h); i++) { wchar_t t[200] = L""; GetMenuStringW(h, (UINT)i, t, 200, MF_BYPOSITION); char say[400] = ""; WideCharToMultiByte(CP_UTF8, 0, t, -1, say, sizeof say, nullptr, nullptr); const UINT q = GetMenuItemID(h, i); char vb[100] = ""; if (q != 0 && q != UINT_MAX) menu->GetCommandString(q - 1, GCS_VERBA, nullptr, vb, sizeof vb); printf("entry %d: %s [%s]\n", i, say, vb); if (!verb.empty() && (std::wstring(vb, vb + strlen(vb)) == verb || StrStrIW(t, verb.c_str()))) found = (int)q; }
    if (!verb.empty()) { if (found < 1) { puts("no such entry"); return 1; } CMINVOKECOMMANDINFO q{ sizeof q }; q.hwnd = w; q.lpVerb = MAKEINTRESOURCEA(found - 1); q.nShow = SW_SHOWNORMAL; menu->InvokeCommand(&q); pump(2500);
        if (!text.empty()) for (HWND x = nullptr; (x = FindWindowExW(nullptr, x, nullptr, nullptr));) { DWORD p; GetWindowThreadProcessId(x, &p); if (p != GetCurrentProcessId() || x == w || !IsWindowVisible(x)) continue; EnumChildWindows(x, [](HWND e, LPARAM) -> BOOL { wchar_t k[40]; GetClassNameW(e, k, 40); if (!_wcsicmp(k, L"Edit")) { SendMessageW(e, WM_SETTEXT, 0, (LPARAM)text.c_str()); SendMessageW(e, EM_SETSEL, (WPARAM)-1, 0); } return TRUE; }, 0); }
        pump(500); ready(); pump(600000); return 0; }
    POINT p{}; v->GetItemPosition(child, &p); HWND list = nullptr; if (ComPtr<IShellView> sv; SUCCEEDED(browser->GetCurrentView(IID_PPV_ARGS(&sv)))) sv->GetWindow(&list); RECT lr; GetWindowRect(list ? list : w, &lr); SetTimer(w, 1, 900, [](HWND x, UINT, UINT_PTR t, DWORD) { KillTimer(x, t); ready(); });
    TrackPopupMenu(h, TPM_LEFTALIGN | TPM_TOPALIGN, lr.left + (LONG)(170 * dpi / 96), lr.top + (LONG)((34 + 29 * (at + 1) + 2) * dpi / 96), 0, w, nullptr); pump(600000); return 0;
}
