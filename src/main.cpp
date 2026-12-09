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
#include "md_parser.hpp"
#include "renderer.hpp"

namespace fs = std::filesystem;

static const wchar_t* kWndClass = L"KeyveilOverlayClass";
static const wchar_t* kMutexName = L"Local\\Keyveil_SingleInstance_Mutex";
static const ULONG_PTR kIpcCmdMagic = 0x4B564C31; // "KVL1"
static const int kHotKeyToggleBrowse = 1; // Alt + /
static const int kHotKeyToggleFocus  = 2; // F9
static const int kHotKeyCycleView    = 3; // F10
static const UINT_PTR kTimerWatch    = 1;

enum class RunMode {
    Standalone,
    Daemon,     // --hide / --watch / --toggle
    FollowExe   // --follow <exe>
};

struct AppCtx {
    HWND hwnd = nullptr;
    std::wstring exeDir;
    std::wstring sheetDir;
    std::vector<keyveil::Sheet> sheets;
    keyveil::RenderState render;

    RunMode runMode = RunMode::Standalone;
    std::wstring followExe;
    bool followSeen = false;
    ULONGLONG startTick = 0;

    bool visible = false;
    bool userHiddenFocus = false;
    bool watchAuto = false;
    std::wstring lastAutoExe;
    ULONGLONG lastDirScanTick = 0;
};

static AppCtx g_app;

static bool DirExists(const std::wstring& p) {
    DWORD attr = GetFileAttributesW(p.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES) && (attr & FILE_ATTRIBUTE_DIRECTORY);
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

    wchar_t home[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, home))) {
        std::wstring d4 = std::wstring(home) + L"\\.config\\keyveil\\sheets";
        if (DirExists(d4)) return d4;
    }
    return d1;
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
            if (entry.is_regular_file()) {
                auto ext = keyveil::ToLower(entry.path().extension().wstring());
                if (ext == L".md") mdPaths.push_back(entry.path());
            }
        }
        std::sort(mdPaths.begin(), mdPaths.end());
        for (const auto& p : mdPaths) {
            loaded.push_back(keyveil::ParseMarkdownFile(p.wstring()));
        }
    }
    g_app.sheets = std::move(loaded);
    if (g_app.sheets.empty()) {
        g_app.render.selectedIdx = 0;
        return;
    }
    if (!prevId.empty()) {
        for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
            if (keyveil::ToLower(g_app.sheets[i].id) == keyveil::ToLower(prevId)) {
                g_app.render.selectedIdx = i;
                return;
            }
        }
    }
    g_app.render.selectedIdx = (std::min)(g_app.render.selectedIdx, (int)g_app.sheets.size() - 1);
    if (g_app.render.selectedIdx < 0) g_app.render.selectedIdx = 0;
}

static int FindSheetIndex(const std::wstring& query) {
    std::wstring q = keyveil::ToLower(query);
    for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
        if (keyveil::ToLower(g_app.sheets[i].id) == q) return i;
        if (keyveil::ToLower(g_app.sheets[i].title) == q) return i;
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
            if (keyveil::ToLower(pe.szExeFile) == exeLower) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static void ApplyWindowStyle() {
    LONG_PTR ex = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW;
    if (!g_app.render.browseMode) {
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
    ShowWindow(g_app.hwnd, SW_HIDE);
    g_app.visible = false;
}

static void DismissBrowse() {
    if (g_app.runMode == RunMode::Standalone && !g_app.watchAuto) {
        PostQuitMessage(0);
    } else {
        HideOverlay();
    }
}

static void ProcessArgs(int argc, wchar_t** argv, bool isIpc) {
    bool hasToggle = false, hasHide = false, hasShow = false, hasQuit = false, hasWatch = false;
    std::wstring sheetArg, followArg, dirArg;

    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--toggle" || a == L"-t") hasToggle = true;
        else if (a == L"--hide") hasHide = true;
        else if (a == L"--show") hasShow = true;
        else if (a == L"--quit" || a == L"-q") hasQuit = true;
        else if (a == L"--watch" || a == L"-w") hasWatch = true;
        else if ((a == L"--sheet" || a == L"-s" || a == L"-f" || a == L"--file") && i + 1 < argc) sheetArg = argv[++i];
        else if (a == L"--follow" && i + 1 < argc) followArg = argv[++i];
        else if (a == L"--dir" && i + 1 < argc) dirArg = argv[++i];
        else if (!a.empty() && a[0] != L'-') sheetArg = a;
    }

    if (hasQuit) {
        PostQuitMessage(0);
        return;
    }
    if (!dirArg.empty() && DirExists(dirArg)) {
        g_app.sheetDir = dirArg;
        LoadAllSheets(false);
    } else {
        LoadAllSheets(true);
    }
    if (hasWatch) {
        g_app.watchAuto = true;
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
    }
    if (!followArg.empty()) {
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
        HideOverlay();
        return;
    }
    if (hasToggle) {
        if (g_app.runMode == RunMode::Standalone) g_app.runMode = RunMode::Daemon;
        if (g_app.visible && g_app.render.browseMode) HideOverlay();
        else {
            g_app.render.browseMode = true;
            g_app.render.scrollY = 0;
            ShowOverlay(true);
        }
        return;
    }
    if (hasShow || !isIpc) {
        if (hasWatch && !hasShow) {
            g_app.render.browseMode = false;
            HideOverlay();
            return;
        }
        g_app.render.browseMode = true;
        g_app.render.scrollY = 0;
        ShowOverlay(true);
    }
}

static void HandleTick() {
    if (g_app.runMode == RunMode::FollowExe) {
        bool running = IsProcessRunning(g_app.followExe);
        if (running) g_app.followSeen = true;
        if (g_app.followSeen && !running) {
            PostQuitMessage(0);
            return;
        }
        if (!g_app.followSeen && GetTickCount64() - g_app.startTick > 25000) {
            PostQuitMessage(0);
            return;
        }
        if (!g_app.render.browseMode) {
            bool fgMatch = running && (GetForegroundExeName() == g_app.followExe);
            bool shouldShow = fgMatch && !g_app.userHiddenFocus;
            if (shouldShow && !g_app.visible) ShowOverlay(false);
            else if (!shouldShow && g_app.visible) HideOverlay();
            else if (shouldShow && g_app.visible) {
                SetWindowPos(g_app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
        return;
    }

    if (g_app.watchAuto && !g_app.render.browseMode) {
        if (GetTickCount64() - g_app.lastDirScanTick > 5000) {
            g_app.lastDirScanTick = GetTickCount64();
            LoadAllSheets(true);
        }
        std::wstring fg = GetForegroundExeName();
        if (fg.empty()) return;
        int matchIdx = -1;
        for (int i = 0; i < (int)g_app.sheets.size(); ++i) {
            for (const auto& p : g_app.sheets[i].processes) {
                if (p == fg) { matchIdx = i; break; }
            }
            if (matchIdx >= 0) break;
        }
        if (matchIdx >= 0 && !g_app.userHiddenFocus) {
            if (g_app.render.selectedIdx != matchIdx || !g_app.visible) {
                g_app.render.selectedIdx = matchIdx;
                ShowOverlay(false);
            } else {
                SetWindowPos(g_app.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        } else if (matchIdx < 0 && g_app.visible && g_app.lastAutoExe != L"") {
            HideOverlay();
        }
        g_app.lastAutoExe = (matchIdx >= 0) ? fg : L"";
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
            if (argv) {
                ProcessArgs(nArgs, argv, true);
                LocalFree(argv);
            }
        }
        return TRUE;
    }
    case WM_HOTKEY:
        if (wp == kHotKeyToggleBrowse) {
            if (g_app.visible && g_app.render.browseMode) {
                if (g_app.runMode == RunMode::FollowExe) {
                    g_app.render.browseMode = false;
                    HandleTick();
                } else {
                    HideOverlay();
                }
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
                else if (g_app.runMode == RunMode::FollowExe || g_app.watchAuto) HandleTick();
                else ShowOverlay(false);
            }
        } else if (wp == kHotKeyCycleView) {
            int next = ((int)g_app.render.viewFilter + 1) % 3;
            g_app.render.viewFilter = (keyveil::ViewFilter)next;
            g_app.render.scrollY = 0;
            if (g_app.visible) ShowOverlay(g_app.render.browseMode);
        }
        return 0;
    case WM_TIMER:
        if (wp == kTimerWatch) HandleTick();
        return 0;
    case WM_KEYDOWN:
        if (g_app.render.browseMode) {
            if (wp == VK_ESCAPE) { DismissBrowse(); return 0; }
            if (wp == VK_DOWN && !g_app.sheets.empty()) {
                g_app.render.selectedIdx = (g_app.render.selectedIdx + 1) % (int)g_app.sheets.size();
                g_app.render.scrollY = 0;
                ShowOverlay(true);
                return 0;
            }
            if (wp == VK_UP && !g_app.sheets.empty()) {
                g_app.render.selectedIdx = (g_app.render.selectedIdx - 1 + (int)g_app.sheets.size()) % (int)g_app.sheets.size();
                g_app.render.scrollY = 0;
                ShowOverlay(true);
                return 0;
            }
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (g_app.render.browseMode) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_app.render.scrollY -= (delta / 120) * 42;
            keyveil::RenderWindow(hwnd, g_app.sheets, g_app.render);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (g_app.render.browseMode) {
            float mx = (float)(short)LOWORD(lp);
            float my = (float)(short)HIWORD(lp);
            for (const auto& hr : g_app.render.hitRects) {
                if (hr.rect.Contains(mx, my)) {
                    if (hr.kind == 1) {
                        g_app.render.selectedIdx = hr.index;
                        g_app.render.scrollY = 0;
                        ShowOverlay(true);
                    } else if (hr.kind == 2) {
                        g_app.render.browseMode = false;
                        g_app.userHiddenFocus = false;
                        ShowOverlay(false);
                    } else if (hr.kind == 3) {
                        DismissBrowse();
                    } else if (hr.kind == 4) {
                        g_app.render.viewFilter = (keyveil::ViewFilter)hr.index;
                        g_app.render.scrollY = 0;
                        ShowOverlay(true);
                    }
                    break;
                }
            }
        }
        return 0;
    case WM_DESTROY:
        UnregisterHotKey(hwnd, kHotKeyToggleBrowse);
        UnregisterHotKey(hwnd, kHotKeyToggleFocus);
        UnregisterHotKey(hwnd, kHotKeyCycleView);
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

    Gdiplus::GdiplusStartupInput gsi;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gsi, nullptr);

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    g_app.hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kWndClass, L"Keyveil", WS_POPUP,
        0, 0, 940, 620, nullptr, nullptr, hInst, nullptr
    );

    RegisterHotKey(g_app.hwnd, kHotKeyToggleBrowse, MOD_ALT, VK_OEM_2);
    RegisterHotKey(g_app.hwnd, kHotKeyToggleFocus, 0, VK_F9);
    RegisterHotKey(g_app.hwnd, kHotKeyCycleView, 0, VK_F10);
    SetTimer(g_app.hwnd, kTimerWatch, 180, nullptr);

    int nArgs = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &nArgs);
    if (argv) {
        ProcessArgs(nArgs, argv, false);
        LocalFree(argv);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
