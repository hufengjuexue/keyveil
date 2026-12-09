#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "md_parser.hpp"
#include "renderer.hpp"
#include "editor_dialogs.hpp"

namespace fs = std::filesystem;

static const wchar_t* kWndClass = L"KeyveilOverlayClass";
static const wchar_t* kMutexName = L"Local\\Keyveil_SingleInstance_Mutex";
static const ULONG_PTR kIpcCmdMagic = 0x4B564C32; // "KVL2"
static const UINT WM_TRAYICON = WM_APP + 1;

static const int kHotKeyToggleBrowse = 1; // Alt + /
static const int kHotKeyToggleFocus  = 2; // F9
static const int kHotKeyCycleView    = 3; // F10
static const int kHotKeyUnlockMove   = 4; // F8
static const int kHotKeyCornerUL     = 5; // Alt + Left
static const int kHotKeyCornerUR     = 6; // Alt + Up
static const int kHotKeyCornerDR     = 7; // Alt + Right
static const int kHotKeyCornerDL     = 8; // Alt + Down

static const UINT_PTR kTimerWatch    = 1;

enum class RunMode { Standalone, Daemon, FollowExe };

struct AppCtx {
    HWND hwnd = nullptr;
    std::wstring exeDir;
    std::wstring sheetDir;
    std::wstring statePath;
    std::vector<keyveil::Sheet> sheets;
    keyveil::RenderState render;

    RunMode runMode = RunMode::Standalone;
    std::wstring followExe;
    bool followSeen = false;
    ULONGLONG startTick = 0;

    bool visible = false;
    bool userHiddenFocus = false;
    bool trayAdded = false;
    HICON trayIcon = nullptr;
    std::wstring lastAutoExe;
    ULONGLONG lastDirScanTick = 0;
    ULONGLONG lastMtimeCheck = 0;

    bool dragging = false;
    POINT dragOffset{};
    bool peekActive = false;
    ULONGLONG peekPressTick = 0;
};

static AppCtx g_app;

static bool DirExists(const std::wstring& p) {
    DWORD attr = GetFileAttributesW(p.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

static std::wstring GetConfigRoot() {
    wchar_t home[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, home))) {
        return std::wstring(home) + L"\\.config\\keyveil";
    }
    return g_app.exeDir;
}

static std::wstring ResolveSheetDir(const std::wstring& exeDir) {
    wchar_t envBuf[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(L"KEYVEIL_DIR", envBuf, MAX_PATH * 2);
    if (n > 0 && DirExists(envBuf)) return envBuf;

    std::wstring d1 = exeDir + L"\\sheets";
    if (DirExists(d1)) return d1;

    std::wstring d2 = exeDir + L"\\cheatsheets";
    if (DirExists(d2)) return d2;

    wchar_t cwdBuf[MAX_PATH]{};
    if (GetCurrentDirectoryW(MAX_PATH, cwdBuf)) {
        std::wstring d3 = std::wstring(cwdBuf) + L"\\sheets";
        if (DirExists(d3)) return d3;
    }

    std::wstring d4 = GetConfigRoot() + L"\\sheets";
    fs::create_directories(d4);
    return d4;
}

static void LoadStateIni() {
    std::ifstream fin(g_app.statePath.c_str(), std::ios::binary);
    if (!fin) return;
    std::string raw((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    std::wstringstream ss(keyveil::Utf8ToWide(raw));
    std::wstring ln;
    while (std::getline(ss, ln)) {
        ln = keyveil::Trim(ln);
        size_t eq = ln.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring k = keyveil::Trim(ln.substr(0, eq));
        std::wstring v = keyveil::Trim(ln.substr(eq + 1));
        if (k == L"watch_auto") g_app.render.watchAuto = (v == L"1");
        else if (k == L"used_only") g_app.render.usedKeysOnly = (v == L"1");
        else if (k == L"peek_key_mode") { try { g_app.render.peekKeyMode = (std::max)(0, (std::min)(3, std::stoi(v))); } catch (...) {} }
        else if (k.rfind(L"pos.", 0) == 0) {
            std::wstring id = k.substr(4);
            int x = 0, y = 0, a = 240, has = 0;
            if (swscanf_s(v.c_str(), L"%d,%d,%d,%d", &has, &x, &y, &a) >= 3) {
                keyveil::SheetRuntimePos p;
                p.hasCustomPos = (has != 0);
                p.x = x; p.y = y;
                p.alpha = (BYTE)(std::max)(110, (std::min)(255, a));
                g_app.render.posPrefs[id] = p;
            }
        }
    }
}

static void SaveStateIni() {
    fs::create_directories(fs::path(g_app.statePath).parent_path());
    std::wstringstream ss;
    ss << L"watch_auto=" << (g_app.render.watchAuto ? 1 : 0) << L"\n";
    ss << L"used_only=" << (g_app.render.usedKeysOnly ? 1 : 0) << L"\n";
    ss << L"peek_key_mode=" << g_app.render.peekKeyMode << L"\n";
    for (const auto& kv : g_app.render.posPrefs) {
        ss << L"pos." << kv.first << L"="
           << (kv.second.hasCustomPos ? 1 : 0) << L","
           << kv.second.x << L"," << kv.second.y << L"," << (int)kv.second.alpha << L"\n";
    }
    std::string utf8 = keyveil::WideToUtf8(ss.str());
    std::ofstream fout(g_app.statePath.c_str(), std::ios::binary | std::ios::trunc);
    if (fout) fout.write(utf8.data(), (std::streamsize)utf8.size());
}

static void EnsureTrayIcon(bool show) {
    if (show && !g_app.trayAdded) {
        if (!g_app.trayIcon) {
            g_app.trayIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
            if (!g_app.trayIcon) {
                Gdiplus::Bitmap bmp(16, 16, PixelFormat32bppARGB);
                Gdiplus::Graphics g(&bmp);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                Gdiplus::GraphicsPath p; keyveil::AddRoundRect(p, 1, 1, 14, 14, 4);
                Gdiplus::SolidBrush bg(Gdiplus::Color(255, 138, 92, 224));
                g.FillPath(&bg, &p);
                Gdiplus::FontFamily ff(L"Segoe UI");
                Gdiplus::Font f(&ff, 11.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush tb(Gdiplus::Color(255, 255, 232, 160));
                Gdiplus::StringFormat cf; cf.SetAlignment(Gdiplus::StringAlignmentCenter); cf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(L"K", 1, &f, Gdiplus::RectF(0, 0, 16, 16), &cf, &tb);
                bmp.GetHICON(&g_app.trayIcon);
            }
        }
        NOTIFYICONDATAW nid{ sizeof(nid) };
        nid.hWnd = g_app.hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = g_app.trayIcon;
        wcscpy_s(nid.szTip, L"Keyveil · 单击打开 / 右键菜单 (Alt+/)");
        Shell_NotifyIconW(NIM_ADD, &nid);
        g_app.trayAdded = true;
    } else if (!show && g_app.trayAdded) {
        NOTIFYICONDATAW nid{ sizeof(nid) };
        nid.hWnd = g_app.hwnd;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_app.trayAdded = false;
    }
}

static void LoadAllSheets(bool keepSelection) {
    std::wstring prevId;
    if (keepSelection && !g_app.sheets.empty() && g_app.render.selectedIdx >= 0 && g_app.render.selectedIdx < (int)g_app.sheets.size()) {
        prevId = g_app.sheets[g_app.render.selectedIdx].id;
    }
    std::vector<keyveil::Sheet> loaded;
    if (DirExists(g_app.sheetDir)) {
        std::vector<fs::path> mdPaths;
        for (const auto& entry : fs::directory_iterator(g_app.sheetDir)) {
            if (entry.is_regular_file() && keyveil::ToLower(entry.path().extension().wstring()) == L".md") {
                mdPaths.push_back(entry.path());
            }
        }
        std::sort(mdPaths.begin(), mdPaths.end());
        for (const auto& p : mdPaths) loaded.push_back(keyveil::ParseMarkdownFile(p.wstring()));
    }
    g_app.sheets = std::move(loaded);
    if (g_app.sheets.empty()) { g_app.render.selectedIdx = 0; g_app.render.pageIdx = 0; return; }
    if (!prevId.empty()) {
        for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
            if (keyveil::ToLower(g_app.sheets[i].id) == keyveil::ToLower(prevId)) {
                g_app.render.selectedIdx = i;
                g_app.render.pageIdx = (std::min)(g_app.render.pageIdx, (int)g_app.sheets[i].pages.size() - 1);
                if (g_app.render.pageIdx < 0) g_app.render.pageIdx = 0;
                return;
            }
        }
    }
    g_app.render.selectedIdx = (std::max)(0, (std::min)(g_app.render.selectedIdx, (int)g_app.sheets.size() - 1));
    g_app.render.pageIdx = 0;
}

static int FindSheetIndex(const std::wstring& query) {
    std::wstring q = keyveil::ToLower(query);
    for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
        if (keyveil::ToLower(g_app.sheets[i].id) == q || keyveil::ToLower(g_app.sheets[i].title) == q) return i;
    }
    if (GetFileAttributesW(query.c_str()) != INVALID_FILE_ATTRIBUTES) {
        keyveil::Sheet custom = keyveil::ParseMarkdownFile(query);
        for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
            if (keyveil::ToLower(g_app.sheets[i].path) == keyveil::ToLower(custom.path)) return i;
        }
        g_app.sheets.push_back(custom);
        return (int)g_app.sheets.size() - 1;
    }
    return -1;
}

static std::wstring GetForegroundExeName() {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == g_app.hwnd) return L"";
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (!pid) return L"";
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";
    wchar_t buf[MAX_PATH]{};
    DWORD sz = MAX_PATH;
    std::wstring res;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &sz)) {
        const wchar_t* sl = wcsrchr(buf, L'\\');
        res = keyveil::ToLower(sl ? sl + 1 : buf);
    }
    CloseHandle(hProc);
    return res;
}

static bool IsProcessRunning(const std::wstring& exeLower) {
    if (exeLower.empty()) return false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{ sizeof(pe) };
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (keyveil::ToLower(pe.szExeFile) == exeLower) { found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static void ApplyWindowStyle() {
    LONG_PTR ex = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    if (!g_app.render.browseMode && !g_app.render.unlockedMove) {
        ex |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    }
    SetWindowLongPtrW(g_app.hwnd, GWL_EXSTYLE, ex);
}

static void ShowOverlay(bool activateIfBrowse) {
    ApplyWindowStyle();
    keyveil::RenderWindow(g_app.hwnd, g_app.sheets, g_app.render);
    if (g_app.render.browseMode && activateIfBrowse) {
        ShowWindow(g_app.hwnd, SW_SHOW);
        SetForegroundWindow(g_app.hwnd);
    } else {
        ShowWindow(g_app.hwnd, SW_SHOWNOACTIVATE);
    }
    SetWindowPos(g_app.hwnd, HWND_TOPMOST, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | ((g_app.render.browseMode && activateIfBrowse) ? 0 : SWP_NOACTIVATE));
    g_app.visible = true;
}

static void HideOverlay() {
    g_app.render.unlockedMove = false;
    ShowWindow(g_app.hwnd, SW_HIDE);
    g_app.visible = false;
}

static void DismissBrowse() {
    if (g_app.runMode == RunMode::Standalone && !g_app.render.watchAuto) {
        PostQuitMessage(0);
    } else {
        HideOverlay();
    }
}

static std::wstring MakeSafeSlug(const std::wstring& title) {
    std::wstring s;
    for (wchar_t c : title) {
        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-' || c == L'_') {
            s.push_back((wchar_t)towlower(c));
        } else if (c == L' ') {
            s.push_back(L'-');
        }
    }
    if (s.empty()) s = L"game-" + std::to_wstring(GetTickCount64() % 100000);
    return s;
}

static void ProcessArgs(int argc, wchar_t** argv, bool isIpc) {
    bool hasToggle = false, hasHide = false, hasShow = false, hasQuit = false, hasWatch = false, hasOneshot = false, hasTray = false;
    std::wstring sheetArg, followArg, dirArg;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--toggle" || a == L"-t") hasToggle = true;
        else if (a == L"--hide") hasHide = true;
        else if (a == L"--show") hasShow = true;
        else if (a == L"--quit" || a == L"-q") hasQuit = true;
        else if (a == L"--watch" || a == L"-w") hasWatch = true;
        else if (a == L"--tray") hasTray = true;
        else if (a == L"--oneshot") hasOneshot = true;
        else if (a == L"--used-only") g_app.render.usedKeysOnly = true;
        else if (a == L"--all-keys") g_app.render.usedKeysOnly = false;
        else if ((a == L"--sheet" || a == L"-s" || a == L"-f" || a == L"--file") && i + 1 < argc) sheetArg = argv[++i];
        else if (a == L"--follow" && i + 1 < argc) followArg = argv[++i];
        else if (a == L"--dir" && i + 1 < argc) dirArg = argv[++i];
        else if (!a.empty() && a[0] != L'-') sheetArg = a;
    }

    if (hasQuit) { PostQuitMessage(0); return; }
    if (!dirArg.empty() && DirExists(dirArg)) {
        g_app.sheetDir = dirArg;
        LoadAllSheets(false);
    } else {
        LoadAllSheets(true);
    }
    if (hasWatch) {
        g_app.render.watchAuto = true;
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
        EnsureTrayIcon(true);
    }
    if (hasTray && !hasOneshot) {
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
        EnsureTrayIcon(true);
    }
    if (!followArg.empty() && !(isIpc && g_app.runMode == RunMode::Daemon)) {
        g_app.runMode = RunMode::FollowExe;
        g_app.followExe = keyveil::ToLower(followArg);
        g_app.followSeen = false;
        g_app.startTick = GetTickCount64();
    }

    if (!sheetArg.empty()) {
        int idx = FindSheetIndex(sheetArg);
        if (idx >= 0) {
            if (isIpc && g_app.visible && !g_app.render.browseMode && g_app.render.selectedIdx == idx) {
                HideOverlay();
                return;
            }
            g_app.render.selectedIdx = idx;
            g_app.render.pageIdx = 0;
            g_app.render.browseMode = false;
            g_app.userHiddenFocus = false;
            if (g_app.runMode == RunMode::FollowExe) {
                if (GetForegroundExeName() == g_app.followExe) ShowOverlay(false);
                else HideOverlay();
            } else {
                ShowOverlay(false);
            }
            return;
        }
    }

    if (hasHide) {
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
        EnsureTrayIcon(true);
        HideOverlay();
        return;
    }
    if (hasToggle) {
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
        EnsureTrayIcon(true);
        if (g_app.visible && g_app.render.browseMode) HideOverlay();
        else { g_app.render.browseMode = true; g_app.render.scrollY = 0; ShowOverlay(true); }
        return;
    }
    if (hasShow || !isIpc) {
        // Default launch without --oneshot enters lightweight Daemon tray mode (like WindSend)
        if (!hasOneshot && g_app.runMode == RunMode::Standalone) {
            g_app.runMode = RunMode::Daemon;
            EnsureTrayIcon(true);
        }
        if (hasWatch && !hasShow) { g_app.render.browseMode = false; HideOverlay(); return; }
        g_app.render.browseMode = true;
        g_app.render.scrollY = 0;
        ShowOverlay(true);
    }
}

static void CheckHotReload() {
    if (g_app.sheets.empty() || g_app.render.selectedIdx < 0 || g_app.render.selectedIdx >= (int)g_app.sheets.size()) return;
    auto& sh = g_app.sheets[g_app.render.selectedIdx];
    FILETIME cur = keyveil::GetFileMTime(sh.path);
    if (cur.dwLowDateTime != sh.lastWriteTime.dwLowDateTime || cur.dwHighDateTime != sh.lastWriteTime.dwHighDateTime) {
        sh = keyveil::ParseMarkdownFile(sh.path);
        g_app.render.pageIdx = (std::min)(g_app.render.pageIdx, (std::max)(0, (int)sh.pages.size() - 1));
        if (g_app.visible) ShowOverlay(g_app.render.browseMode);
    }
}

static void HandleTick() {
    ULONGLONG now = GetTickCount64();
    if (now - g_app.lastMtimeCheck > 600) {
        g_app.lastMtimeCheck = now;
        CheckHotReload();
    }

    // 1. Track game lifecycle & determine whether an active target game is in foreground
    bool targetActive = false;
    if (g_app.runMode == RunMode::FollowExe) {
        bool running = IsProcessRunning(g_app.followExe);
        if (running) g_app.followSeen = true;
        if (g_app.followSeen && !running) { PostQuitMessage(0); return; }
        if (!g_app.followSeen && now - g_app.startTick > 25000) { PostQuitMessage(0); return; }
        targetActive = running && (GetForegroundExeName() == g_app.followExe);
    } else if (g_app.render.watchAuto) {
        if (now - g_app.lastDirScanTick > 5000) {
            g_app.lastDirScanTick = now;
            LoadAllSheets(true);
        }
        std::wstring fg = GetForegroundExeName();
        int matchIdx = -1;
        if (!fg.empty()) {
            for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
                for (const auto& p : g_app.sheets[i].processes) {
                    if (p == fg) { matchIdx = i; break; }
                }
                if (matchIdx >= 0) break;
            }
        }
        if (matchIdx >= 0) {
            if (g_app.render.selectedIdx != matchIdx) {
                g_app.render.selectedIdx = matchIdx;
                g_app.render.pageIdx = 0;
                if (g_app.visible && !g_app.render.browseMode) ShowOverlay(false);
            }
            targetActive = true;
        }
        g_app.lastAutoExe = (matchIdx >= 0) ? fg : L"";
    } else {
        targetActive = true;
    }

    if (g_app.render.browseMode) return;

    // 2. Determine visibility (Peek Hold vs Normal Toggle)
    bool wantShow = false;
    if (g_app.render.unlockedMove) {
        wantShow = true;
    } else if (g_app.render.peekKeyMode != 0) {
        int vk = (g_app.render.peekKeyMode == 1) ? VK_OEM_3 : ((g_app.render.peekKeyMode == 2) ? VK_LMENU : VK_CAPITAL);
        bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (down) {
            if (g_app.peekPressTick == 0) g_app.peekPressTick = now;
            ULONGLONG holdDelay = (g_app.render.peekKeyMode == 2) ? 160ULL : 0ULL; // anti-Alt+Tab flash
            if (targetActive && (now - g_app.peekPressTick >= holdDelay)) {
                g_app.peekActive = true;
                wantShow = true;
            }
        } else {
            g_app.peekPressTick = 0;
            g_app.peekActive = false;
        }
    } else {
        wantShow = targetActive && !g_app.userHiddenFocus;
    }

    if (wantShow) {
        if (!g_app.visible) ShowOverlay(false);
        else SetWindowPos(g_app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        if (g_app.visible) HideOverlay();
    }
}

static void SnapToCorner(int corner) {
    if (g_app.render.browseMode || g_app.sheets.empty()) return;
    int W = 0, H = 0;
    keyveil::ComputeWindowSize(g_app.sheets, g_app.render, W, H);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    auto& pref = g_app.render.posPrefs[g_app.sheets[g_app.render.selectedIdx].id];
    pref.hasCustomPos = true;
    if (corner == 0) { pref.x = 18; pref.y = 18; }
    else if (corner == 1) { pref.x = sw - W - 18; pref.y = 18; }
    else if (corner == 2) { pref.x = sw - W - 18; pref.y = sh - H - 18; }
    else { pref.x = 18; pref.y = sh - H - 18; }
    SaveStateIni();
    if (g_app.visible) ShowOverlay(false);
}

static void ShowTrayMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 5001, L"打开 Keyveil 编辑器与总览 (Alt+/)");
    AppendMenuW(m, MF_STRING | (g_app.render.watchAuto ? MF_CHECKED : 0), 5002, L"自动切换前台游戏");
    AppendMenuW(m, MF_STRING | (g_app.render.usedKeysOnly ? MF_CHECKED : 0), 5006, L"只显示已绑定键位 (精简模式)");
    const wchar_t* trayPeek = (g_app.render.peekKeyMode == 1) ? L"按住偷看：按住 ~" : (g_app.render.peekKeyMode == 2 ? L"按住偷看：按住 Alt" : (g_app.render.peekKeyMode == 3 ? L"按住偷看：按住 Caps" : L"按住偷看：关闭 (常显)"));
    AppendMenuW(m, MF_STRING | (g_app.render.peekKeyMode != 0 ? MF_CHECKED : 0), 5003, trayPeek);
    AppendMenuW(m, MF_STRING | (g_app.render.unlockedMove ? MF_CHECKED : 0), 5004, L"解锁拖动摆位 / 透明度 (F8)");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 5005, L"退出 Keyveil");

    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(g_app.hwnd);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_app.hwnd, nullptr);
    DestroyMenu(m);

    if (cmd == 5001) { g_app.render.browseMode = true; ShowOverlay(true); }
    else if (cmd == 5002) {
        g_app.render.watchAuto = !g_app.render.watchAuto;
        if (g_app.render.watchAuto) g_app.runMode = RunMode::Daemon;
        SaveStateIni();
    } else if (cmd == 5006) {
        g_app.render.usedKeysOnly = !g_app.render.usedKeysOnly;
        SaveStateIni();
        if (g_app.visible) ShowOverlay(g_app.render.browseMode);
    } else if (cmd == 5003) {
        g_app.render.peekKeyMode = (g_app.render.peekKeyMode + 1) % 4;
        if (g_app.render.peekKeyMode != 0 && g_app.visible && !g_app.render.browseMode) HideOverlay();
        SaveStateIni();
    } else if (cmd == 5004) {
        g_app.render.unlockedMove = !g_app.render.unlockedMove;
        if (!g_app.render.browseMode) ShowOverlay(false);
    } else if (cmd == 5005) {
        PostQuitMessage(0);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COPYDATA: {
        auto* cds = (COPYDATASTRUCT*)lp;
        if (cds && cds->dwData == kIpcCmdMagic && cds->lpData) {
            std::wstring cmd((const wchar_t*)cds->lpData, cds->cbData / sizeof(wchar_t));
            int nArgs = 0;
            LPWSTR* argv = CommandLineToArgvW(cmd.c_str(), &nArgs);
            if (argv) { ProcessArgs(nArgs, argv, true); LocalFree(argv); }
        }
        return TRUE;
    }
    case WM_TRAYICON:
        if (lp == WM_RBUTTONUP) ShowTrayMenu();
        else if (lp == WM_LBUTTONUP) {
            if (g_app.visible && g_app.render.browseMode) HideOverlay();
            else { LoadAllSheets(true); g_app.render.browseMode = true; g_app.render.scrollY = 0; ShowOverlay(true); }
        }
        return 0;
    case WM_HOTKEY:
        if (wp == kHotKeyToggleBrowse) {
            if (g_app.visible && g_app.render.browseMode) {
                if (g_app.runMode == RunMode::FollowExe || g_app.render.watchAuto) {
                    g_app.render.browseMode = false;
                    HandleTick();
                } else HideOverlay();
            } else {
                LoadAllSheets(true);
                g_app.render.browseMode = true;
                g_app.render.scrollY = 0;
                ShowOverlay(true);
            }
        } else if (wp == kHotKeyToggleFocus) {
            if (!g_app.render.browseMode) {
                g_app.userHiddenFocus = !g_app.userHiddenFocus;
                if (g_app.userHiddenFocus) HideOverlay();
                else if (g_app.runMode == RunMode::FollowExe || g_app.render.watchAuto) HandleTick();
                else ShowOverlay(false);
            }
        } else if (wp == kHotKeyCycleView) {
            if (!g_app.sheets.empty() && g_app.render.selectedIdx < (int)g_app.sheets.size() &&
                g_app.sheets[g_app.render.selectedIdx].pages.size() > 1) {
                auto& sh = g_app.sheets[g_app.render.selectedIdx];
                g_app.render.pageIdx = (g_app.render.pageIdx + 1) % (int)sh.pages.size();
            } else {
                g_app.render.viewFilter = (keyveil::ViewFilter)(((int)g_app.render.viewFilter + 1) % 3);
            }
            g_app.render.scrollY = 0;
            if (g_app.visible) ShowOverlay(g_app.render.browseMode);
        } else if (wp == kHotKeyUnlockMove) {
            if (!g_app.render.browseMode && g_app.visible) {
                g_app.render.unlockedMove = !g_app.render.unlockedMove;
                ShowOverlay(false);
            }
        } else if (wp == kHotKeyCornerUL) SnapToCorner(0);
        else if (wp == kHotKeyCornerUR) SnapToCorner(1);
        else if (wp == kHotKeyCornerDR) SnapToCorner(2);
        else if (wp == kHotKeyCornerDL) SnapToCorner(3);
        return 0;
    case WM_TIMER:
        if (wp == kTimerWatch) HandleTick();
        return 0;
    case WM_KEYDOWN:
        if (g_app.render.browseMode) {
            if (wp == VK_ESCAPE) { DismissBrowse(); return 0; }
            if (wp == VK_DOWN && !g_app.sheets.empty()) {
                g_app.render.selectedIdx = (g_app.render.selectedIdx + 1) % (int)g_app.sheets.size();
                g_app.render.pageIdx = 0; g_app.render.scrollY = 0;
                ShowOverlay(true); return 0;
            }
            if (wp == VK_UP && !g_app.sheets.empty()) {
                g_app.render.selectedIdx = (g_app.render.selectedIdx - 1 + (int)g_app.sheets.size()) % (int)g_app.sheets.size();
                g_app.render.pageIdx = 0; g_app.render.scrollY = 0;
                ShowOverlay(true); return 0;
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (g_app.render.browseMode) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_app.render.scrollY -= (delta / 120) * 42;
            keyveil::RenderWindow(hwnd, g_app.sheets, g_app.render);
        } else if (g_app.render.unlockedMove && !g_app.sheets.empty()) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            auto& pref = g_app.render.posPrefs[g_app.sheets[g_app.render.selectedIdx].id];
            int na = (int)pref.alpha + (delta / 120) * 14;
            pref.alpha = (BYTE)(std::max)(110, (std::min)(255, na));
            SaveStateIni();
            keyveil::RenderWindow(hwnd, g_app.sheets, g_app.render);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (!g_app.render.browseMode && g_app.render.unlockedMove) {
            RECT r; GetWindowRect(hwnd, &r);
            POINT pt; GetCursorPos(&pt);
            g_app.dragging = true;
            g_app.dragOffset = { pt.x - r.left, pt.y - r.top };
            SetCapture(hwnd);
            return 0;
        }
        if (g_app.render.browseMode) {
            float mx = (float)(short)LOWORD(lp), my = (float)(short)HIWORD(lp);
            for (const auto& hr : g_app.render.hitRects) {
                if (!hr.rect.Contains(mx, my)) continue;
                using HK = keyveil::HitKind;
                if (hr.kind == HK::SheetItem) {
                    g_app.render.selectedIdx = hr.index; g_app.render.pageIdx = 0; g_app.render.scrollY = 0;
                    ShowOverlay(true);
                } else if (hr.kind == HK::PinFocus) {
                    g_app.render.browseMode = false; g_app.userHiddenFocus = false;
                    ShowOverlay(false);
                } else if (hr.kind == HK::Close) {
                    DismissBrowse();
                } else if (hr.kind == HK::ViewFilterBtn) {
                    g_app.render.viewFilter = (keyveil::ViewFilter)hr.index; g_app.render.scrollY = 0;
                    ShowOverlay(true);
                } else if (hr.kind == HK::PageTab) {
                    g_app.render.pageIdx = hr.index; g_app.render.scrollY = 0;
                    ShowOverlay(true);
                } else if (hr.kind == HK::ToggleWatch) {
                    g_app.render.watchAuto = !g_app.render.watchAuto;
                    if (g_app.render.watchAuto) {
                        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
                        EnsureTrayIcon(true);
                    }
                    SaveStateIni();
                    ShowOverlay(true);
                } else if (hr.kind == HK::ToggleUsedOnly) {
                    g_app.render.usedKeysOnly = !g_app.render.usedKeysOnly;
                    SaveStateIni();
                    ShowOverlay(true);
                } else if (hr.kind == HK::TogglePeek) {
                    g_app.render.peekKeyMode = (g_app.render.peekKeyMode + 1) % 4;
                    SaveStateIni();
                    ShowOverlay(true);
                } else if (hr.kind == HK::NewSheet) {
                    std::wstring newTitle, newProcs;
                    if (keyveil::ShowProcessOrNewDialog(hwnd, true, L"", L"", newTitle, newProcs)) {
                        std::wstring slug = MakeSafeSlug(newTitle);
                        std::wstring path = g_app.sheetDir + L"\\" + slug + L".md";
                        keyveil::Sheet ns;
                        ns.id = slug; ns.path = path; ns.title = newTitle;
                        std::wstringstream pss(newProcs); std::wstring pr;
                        while (std::getline(pss, pr, L',')) {
                            pr = keyveil::ToLower(keyveil::Trim(pr));
                            if (!pr.empty()) ns.processes.push_back(pr);
                        }
                        ns.pages.push_back({L"默认", {}, {}});
                        fs::create_directories(g_app.sheetDir);
                        keyveil::SaveSheetToMarkdown(ns);
                        LoadAllSheets(false);
                        int ni = FindSheetIndex(slug);
                        if (ni >= 0) g_app.render.selectedIdx = ni;
                        g_app.render.pageIdx = 0;
                        ShowOverlay(true);
                    }
                } else if (hr.kind == HK::BindProcess && !g_app.sheets.empty()) {
                    auto& sh = g_app.sheets[g_app.render.selectedIdx];
                    std::wstring curP;
                    for (size_t i = 0; i < sh.processes.size(); ++i) {
                        if (i > 0) curP += L", ";
                        curP += sh.processes[i];
                    }
                    std::wstring outTitle, outProcs;
                    if (keyveil::ShowProcessOrNewDialog(hwnd, false, sh.title, curP, outTitle, outProcs)) {
                        if (!outTitle.empty()) sh.title = outTitle;
                        sh.processes.clear();
                        std::wstringstream pss(outProcs); std::wstring pr;
                        while (std::getline(pss, pr, L',')) {
                            pr = keyveil::ToLower(keyveil::Trim(pr));
                            if (!pr.empty()) sh.processes.push_back(pr);
                        }
                        keyveil::SaveSheetToMarkdown(sh);
                        ShowOverlay(true);
                    }
                } else if (hr.kind == HK::AddPage && !g_app.sheets.empty()) {
                    std::wstring pname;
                    if (keyveil::ShowPromptTextDialog(hwnd, L"新增场景分页", L"输入新场景名称（例如：载具驾驶、Boss战）：", L"", pname)) {
                        auto& sh = g_app.sheets[g_app.render.selectedIdx];
                        sh.pages.push_back({pname, {}, {}});
                        g_app.render.pageIdx = (int)sh.pages.size() - 1;
                        keyveil::SaveSheetToMarkdown(sh);
                        ShowOverlay(true);
                    }
                } else if (hr.kind == HK::AddMove && !g_app.sheets.empty()) {
                    std::wstring mdLine;
                    if (keyveil::ShowAddMoveDialog(hwnd, mdLine)) {
                        auto& sh = g_app.sheets[g_app.render.selectedIdx];
                        auto& pg = sh.pages[(std::max)(0, (std::min)(g_app.render.pageIdx, (int)sh.pages.size() - 1))];
                        if (pg.blocks.empty()) {
                            pg.blocks.push_back({keyveil::BlockKind::H2, false, L"## 出招与说明", {keyveil::ParseInline(L"出招与说明")}});
                        }
                        pg.blocks.push_back({keyveil::BlockKind::ListItem, false, mdLine, {keyveil::ParseInline(mdLine.substr(2))}});
                        keyveil::SaveSheetToMarkdown(sh);
                        ShowOverlay(true);
                    }
                } else if (hr.kind == HK::KeyBind && !g_app.sheets.empty()) {
                    auto& sh = g_app.sheets[g_app.render.selectedIdx];
                    auto& pg = sh.pages[(std::max)(0, (std::min)(g_app.render.pageIdx, (int)sh.pages.size() - 1))];
                    std::wstring curDesc = pg.keymap.count(hr.keyId) ? pg.keymap[hr.keyId] : L"";
                    std::wstring newDesc;
                    if (keyveil::ShowKeyEditDialog(hwnd, keyveil::KeyIdToDisplayName(hr.keyId), curDesc, newDesc)) {
                        if (newDesc.empty()) pg.keymap.erase(hr.keyId);
                        else pg.keymap[hr.keyId] = newDesc;
                        keyveil::SaveSheetToMarkdown(sh);
                        ShowOverlay(true);
                    }
                }
                break;
            }
        }
        return 0;
    case WM_MOUSEMOVE:
        if (g_app.dragging && !g_app.sheets.empty()) {
            POINT pt; GetCursorPos(&pt);
            int nx = pt.x - g_app.dragOffset.x;
            int ny = pt.y - g_app.dragOffset.y;
            SetWindowPos(hwnd, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            auto& pref = g_app.render.posPrefs[g_app.sheets[g_app.render.selectedIdx].id];
            pref.hasCustomPos = true;
            pref.x = nx; pref.y = ny;
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_app.dragging) {
            g_app.dragging = false;
            ReleaseCapture();
            SaveStateIni();
        }
        return 0;
    case WM_DESTROY:
        EnsureTrayIcon(false);
        UnregisterHotKey(hwnd, kHotKeyToggleBrowse);
        UnregisterHotKey(hwnd, kHotKeyToggleFocus);
        UnregisterHotKey(hwnd, kHotKeyCycleView);
        UnregisterHotKey(hwnd, kHotKeyUnlockMove);
        UnregisterHotKey(hwnd, kHotKeyCornerUL);
        UnregisterHotKey(hwnd, kHotKeyCornerUR);
        UnregisterHotKey(hwnd, kHotKeyCornerDR);
        UnregisterHotKey(hwnd, kHotKeyCornerDL);
        KillTimer(hwnd, kTimerWatch);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kWndClass, nullptr);
        if (existing) {
            const wchar_t* rawCmd = GetCommandLineW();
            COPYDATASTRUCT cds{};
            cds.dwData = kIpcCmdMagic;
            cds.cbData = (DWORD)((wcslen(rawCmd) + 1) * sizeof(wchar_t));
            cds.lpData = (PVOID)rawCmd;
            SendMessageTimeoutW(existing, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 1500, nullptr);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        typedef BOOL(WINAPI* FnDpi)(HANDLE);
        auto fn = (FnDpi)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (fn) fn((HANDLE)(INT_PTR)-4);
    }

    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    wchar_t* sl = wcsrchr(exePath, L'\\');
    if (sl) *sl = 0;
    g_app.exeDir = exePath;
    g_app.sheetDir = ResolveSheetDir(g_app.exeDir);
    g_app.statePath = GetConfigRoot() + L"\\keyveil.state.ini";

    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gsi, nullptr);

    LoadStateIni();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    g_app.hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kWndClass, L"Keyveil", WS_POPUP,
        0, 0, 1040, 680, nullptr, nullptr, hInst, nullptr
    );

    RegisterHotKey(g_app.hwnd, kHotKeyToggleBrowse, MOD_ALT, VK_OEM_2);
    RegisterHotKey(g_app.hwnd, kHotKeyToggleFocus,  0, VK_F9);
    RegisterHotKey(g_app.hwnd, kHotKeyCycleView,    0, VK_F10);
    RegisterHotKey(g_app.hwnd, kHotKeyUnlockMove,   0, VK_F8);
    RegisterHotKey(g_app.hwnd, kHotKeyCornerUL, MOD_ALT, VK_LEFT);
    RegisterHotKey(g_app.hwnd, kHotKeyCornerUR, MOD_ALT, VK_UP);
    RegisterHotKey(g_app.hwnd, kHotKeyCornerDR, MOD_ALT, VK_RIGHT);
    RegisterHotKey(g_app.hwnd, kHotKeyCornerDL, MOD_ALT, VK_DOWN);
    SetTimer(g_app.hwnd, kTimerWatch, 70, nullptr);

    int nArgs = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &nArgs);
    if (argv) { ProcessArgs(nArgs, argv, false); LocalFree(argv); }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    if (g_app.trayIcon) DestroyIcon(g_app.trayIcon);
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
