#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <psapi.h>
#include <ole2.h>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>

#include "md_parser.hpp"
#include "json_mini.hpp"
#include "webview_host.hpp"
#include "hud_renderer.hpp"

namespace fs = std::filesystem;
using namespace keyveil;

static constexpr const wchar_t* kHudClass   = L"KeyveilHudOverlayClass";
static constexpr const wchar_t* kMutexName  = L"Local\\KeyveilSingleInstanceMutexV2";
static constexpr UINT WM_TRAYICON           = WM_APP + 101;
static constexpr UINT_PTR kTimerTick        = 1;
static constexpr ULONG_PTR kCopyDataMagic   = 0x4B564C32; // "KVL2"

enum class RunMode { Standalone, Daemon, FollowExe };

enum TrayCmd {
    ID_TRAY_OPEN = 3001,
    ID_TRAY_HUD,
    ID_TRAY_STYLE,
    ID_TRAY_WATCH,
    ID_TRAY_UNLOCK,
    ID_TRAY_FOLDER,
    ID_TRAY_QUIT
};

enum HotkeyId {
    HK_TOGGLE_PANEL = 1,
    HK_UNLOCK_MOVE  = 2,
    HK_NEXT_PAGE    = 3,
    HK_TOGGLE_STYLE = 4
};

static HINSTANCE       g_hInst = nullptr;
static HWND            g_hudHwnd = nullptr;
static WebViewHost     g_panel;
static D2DHudRenderer  g_hudRenderer;
static std::vector<Sheet> g_sheets;
static HudState        g_st;
static std::wstring    g_sheetsDir;
static std::wstring    g_stateIni;
static std::vector<std::wstring> g_sheetOrder;
static RunMode         g_mode = RunMode::Standalone;
static bool            g_trayInstalled = false;
static bool            g_hudVisible = false;
static bool            g_userPinnedHud = false;
static std::wstring    g_followExe;
static bool            g_followSeen = false;
static DWORD           g_followStartTick = 0;
static bool            g_peekActive = false;
static DWORD           g_peekDownTick = 0;
static bool            g_draggingHud = false;
static POINT           g_dragOffset{};

// =========================================================================
// Helpers: Paths, State INI, Resource HTML, Running Processes
// =========================================================================
static std::wstring GetConfigDir() {
    wchar_t prof[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH)) {
        std::wstring d = std::wstring(prof) + L"\\.config";
        CreateDirectoryW(d.c_str(), nullptr);
        d += L"\\keyveil";
        CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }
    return L".";
}

static std::wstring GetSheetsDir() {
    std::wstring d = GetConfigDir() + L"\\sheets";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}

static std::wstring LoadEmbeddedHtml() {
    HRSRC hr = FindResourceW(g_hInst, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!hr) return L"<html><body style='background:#18181b;color:#fff'>UI Resource Missing</body></html>";
    HGLOBAL hg = LoadResource(g_hInst, hr);
    DWORD sz = SizeofResource(g_hInst, hr);
    const char* ptr = (const char*)LockResource(hg);
    if (!ptr || sz == 0) return L"";
    return Utf8ToWide(std::string(ptr, sz));
}

static void LoadStateIni() {
    std::ifstream fin{ fs::path(g_stateIni) };
    if (!fin) return;
    std::string line;
    while (std::getline(fin, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
        if (k == "hudStyle") g_st.hudStyle = atoi(v.c_str());
        else if (k == "kbLayout") g_st.kbLayout = atoi(v.c_str());
        else if (k == "panelAlpha") g_st.panelAlpha = (std::max)(45, (std::min)(98, atoi(v.c_str())));
        else if (k == "watchAuto") g_st.watchAuto = (v == "1");
        else if (k == "peekKeyMode") g_st.peekKeyMode = atoi(v.c_str());
        else if (k == "sheetOrder") {
            g_sheetOrder.clear();
            std::stringstream ss(v);
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) g_sheetOrder.push_back(ToLower(Utf8ToWide(item)));
            }
        }
        else if (k.rfind("pos.", 0) == 0) {
            std::wstring id = Utf8ToWide(k.substr(4));
            int x = 0, y = 0, op = 228, cust = 0;
            if (sscanf(v.c_str(), "%d,%d,%d,%d", &cust, &x, &y, &op) >= 3) {
                g_st.posPrefs[id] = { cust != 0, x, y, op > 0 ? op : 228 };
            }
        }
    }
}

static void SaveStateIni() {
    std::ofstream fout(fs::path(g_stateIni), std::ios::trunc);
    if (!fout) return;
    fout << "hudStyle=" << g_st.hudStyle << "\n";
    fout << "kbLayout=" << g_st.kbLayout << "\n";
    fout << "panelAlpha=" << g_st.panelAlpha << "\n";
    fout << "watchAuto=" << (g_st.watchAuto ? 1 : 0) << "\n";
    fout << "peekKeyMode=" << g_st.peekKeyMode << "\n";
    if (!g_sheetOrder.empty()) {
        fout << "sheetOrder=";
        for (size_t i = 0; i < g_sheetOrder.size(); ++i) {
            if (i > 0) fout << ",";
            fout << WideToUtf8(g_sheetOrder[i]);
        }
        fout << "\n";
    }
    for (const auto& kv : g_st.posPrefs) {
        fout << "pos." << WideToUtf8(kv.first) << "="
             << (kv.second.customPos ? 1 : 0) << ","
             << kv.second.x << "," << kv.second.y << ","
             << kv.second.opacity << "\n";
    }
}

static void ReloadSheets(const std::wstring& keepId = L"") {
    std::wstring prevId = keepId;
    if (prevId.empty() && g_st.selectedIdx >= 0 && g_st.selectedIdx < (int)g_sheets.size()) {
        prevId = g_sheets[g_st.selectedIdx].id;
    }
    g_sheets.clear();
    std::error_code ec;
    if (fs::exists(g_sheetsDir, ec)) {
        for (const auto& entry : fs::directory_iterator(g_sheetsDir, ec)) {
            if (!entry.is_regular_file()) continue;
            if (ToLower(entry.path().extension().wstring()) == L".md") {
                g_sheets.push_back(ParseMarkdownFile(entry.path().wstring()));
            }
        }
    }
    auto orderRank = [](const std::wstring& id) -> int {
        std::wstring lo = ToLower(id);
        for (size_t i = 0; i < g_sheetOrder.size(); ++i) {
            if (g_sheetOrder[i] == lo) return (int)i;
        }
        return 100000;
    };
    std::sort(g_sheets.begin(), g_sheets.end(), [&](const Sheet& a, const Sheet& b) {
        int ra = orderRank(a.id), rb = orderRank(b.id);
        if (ra != rb) return ra < rb;
        return a.title < b.title;
    });
    if (g_sheets.empty()) {
        Sheet def;
        def.id = L"default";
        def.title = L"默认方案";
        def.path = g_sheetsDir + L"\\default.md";
        def.pages.push_back({ L"默认", {}, {} });
        SaveSheetToMarkdown(def);
        g_sheets.push_back(def);
    }
    g_st.selectedIdx = 0;
    if (!prevId.empty()) {
        std::wstring lo = ToLower(prevId);
        for (size_t i = 0; i < g_sheets.size(); ++i) {
            if (ToLower(g_sheets[i].id) == lo) {
                g_st.selectedIdx = (int)i;
                break;
            }
        }
    }
    if (g_st.pageIdx >= (int)g_sheets[g_st.selectedIdx].pages.size()) g_st.pageIdx = 0;
}

static std::wstring GetProcessExeName(DWORD pid) {
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return L"";
    wchar_t path[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring name;
    if (QueryFullProcessImageNameW(hp, 0, path, &sz)) {
        const wchar_t* sl = wcsrchr(path, L'\\');
        name = sl ? (sl + 1) : path;
    }
    CloseHandle(hp);
    return name;
}

static bool IsProcessRunning(const std::wstring& exeLower) {
    DWORD pids[2048] = {}, needed = 0;
    if (!EnumProcesses(pids, sizeof(pids), &needed)) return false;
    DWORD count = needed / sizeof(DWORD);
    for (DWORD i = 0; i < count; ++i) {
        if (!pids[i]) continue;
        std::wstring n = ToLower(GetProcessExeName(pids[i]));
        if (!n.empty() && n == exeLower) return true;
    }
    return false;
}

struct RunningWinInfo { std::wstring title; std::wstring exe; };

static std::vector<RunningWinInfo> ListRunningWindows() {
    std::vector<RunningWinInfo> out;
    std::set<std::wstring> seen;
    auto cb = [](HWND h, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) != nullptr) return TRUE;
        wchar_t t[256] = {};
        if (GetWindowTextW(h, t, 256) <= 0) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId()) return TRUE;
        std::wstring exe = GetProcessExeName(pid);
        if (exe.empty()) return TRUE;
        std::wstring lo = ToLower(exe);
        if (lo == L"explorer.exe" || lo == L"textinputhost.exe" || lo == L"applicationframehost.exe") return TRUE;
        auto* vec = reinterpret_cast<std::vector<RunningWinInfo>*>(lp);
        for (const auto& item : *vec) {
            if (ToLower(item.exe) == lo) return TRUE;
        }
        vec->push_back({ t, exe });
        return TRUE;
    };
    EnumWindows(cb, reinterpret_cast<LPARAM>(&out));
    return out;
}

// =========================================================================
// HUD Control & Tray Icon
// =========================================================================
static void ApplyHudMouseStyle() {
    if (!g_hudHwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g_hudHwnd, GWL_EXSTYLE);
    if (g_st.unlockedMove) ex &= ~WS_EX_TRANSPARENT;
    else ex |= WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_hudHwnd, GWL_EXSTYLE, ex);
}

static void RenderHud() {
    if (!g_hudHwnd) return;
    ApplyHudMouseStyle();
    g_hudRenderer.Render(g_hudHwnd, g_sheets, g_st);
}

static void SetHudVisible(bool vis) {
    g_hudVisible = vis;
    if (!g_hudHwnd) return;
    if (vis) {
        RenderHud();
        ShowWindow(g_hudHwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(g_hudHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else {
        ShowWindow(g_hudHwnd, SW_HIDE);
    }
}

static void EnsureTrayIcon() {
    if (g_trayInstalled || !g_hudHwnd) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hudHwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
    if (!nid.hIcon) nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(nid.szTip, L"Keyveil — 左键打开 / 右键菜单");
    if (Shell_NotifyIconW(NIM_ADD, &nid)) g_trayInstalled = true;
}

static void RemoveTrayIcon() {
    if (!g_trayInstalled || !g_hudHwnd) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_hudHwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_trayInstalled = false;
}

// =========================================================================
// WebView2 Main Panel <-> C++ JSON Bridge
// =========================================================================
static std::string BuildStateJson() {
    int curHudOp = 228;
    if (!g_sheets.empty() && g_st.selectedIdx >= 0 && g_st.selectedIdx < (int)g_sheets.size()) {
        auto it = g_st.posPrefs.find(g_sheets[g_st.selectedIdx].id);
        if (it != g_st.posPrefs.end()) curHudOp = it->second.opacity;
    }
    int curHudPct = (std::max)(30, (std::min)(100, (int)(curHudOp * 100 / 255)));

    std::ostringstream os;
    os << "{\"type\":\"state\""
       << ",\"selectedIdx\":" << g_st.selectedIdx
       << ",\"pageIdx\":" << g_st.pageIdx
       << ",\"hudStyle\":" << g_st.hudStyle
       << ",\"kbLayout\":" << g_st.kbLayout
       << ",\"panelAlpha\":" << g_st.panelAlpha
       << ",\"hudOpacity\":" << curHudPct
       << ",\"watchAuto\":" << (g_st.watchAuto ? "true" : "false")
       << ",\"peekKeyMode\":" << g_st.peekKeyMode
       << ",\"unlockedMove\":" << (g_st.unlockedMove ? "true" : "false")
       << ",\"sheets\":[";
    for (size_t i = 0; i < g_sheets.size(); ++i) {
        const auto& sh = g_sheets[i];
        if (i > 0) os << ",";
        os << "{\"id\":" << JsonEscapeW(sh.id)
           << ",\"title\":" << JsonEscapeW(sh.title)
           << ",\"processes\":[";
        for (size_t k = 0; k < sh.processes.size(); ++k) {
            if (k > 0) os << ",";
            os << JsonEscapeW(sh.processes[k]);
        }
        os << "],\"pages\":[";
        for (size_t p = 0; p < sh.pages.size(); ++p) {
            const auto& pg = sh.pages[p];
            if (p > 0) os << ",";
            os << "{\"name\":" << JsonEscapeW(pg.name) << ",\"keymap\":{";
            bool firstK = true;
            for (const auto& kv : pg.keymap) {
                if (!firstK) os << ",";
                firstK = false;
                os << JsonEscapeW(kv.first) << ":" << JsonEscapeW(kv.second);
            }
            os << "},\"blocks\":[";
            for (size_t b = 0; b < pg.blocks.size(); ++b) {
                const auto& blk = pg.blocks[b];
                if (b > 0) os << ",";
                const char* ks = "p";
                switch (blk.kind) {
                    case BlockKind::H1: ks = "h1"; break;
                    case BlockKind::H2: ks = "h2"; break;
                    case BlockKind::H3: ks = "h3"; break;
                    case BlockKind::ListItem: ks = "li"; break;
                    case BlockKind::TableRow: ks = "table"; break;
                    case BlockKind::Divider: ks = "divider"; break;
                    default: ks = "p"; break;
                }
                os << "{\"kind\":\"" << ks << "\",\"isHeader\":" << (blk.isTableHeader ? "true" : "false")
                   << ",\"raw\":" << JsonEscapeW(blk.rawLine) << ",\"cells\":[";
                for (size_t c = 0; c < blk.cells.size(); ++c) {
                    if (c > 0) os << ",";
                    std::wstring joined;
                    for (const auto& sp : blk.cells[c]) {
                        if (sp.kind == InlineKind::Code) joined += L"`" + sp.text + L"`";
                        else if (sp.kind == InlineKind::Arrow) joined += L":" + sp.text + L":";
                        else joined += sp.text;
                    }
                    os << JsonEscapeW(joined);
                }
                os << "]}";
            }
            os << "]}";
        }
        os << "]}";
    }
    os << "]}";
    return os.str();
}

static void PushStateToPanel() {
    if (g_panel.IsOpen()) g_panel.PostJson(BuildStateJson());
}

static void HandlePanelMessage(const std::string& jsonStr) {
    JVal msg = ParseJson(jsonStr);
    std::string type = msg.str("type");

    if (type == "ready") {
        PushStateToPanel();
        return;
    }
    if (type == "painted") {
        g_panel.RevealIfHidden();
        return;
    }
    if (type == "drag") {
        g_panel.StartWindowDrag();
        return;
    }
    if (type == "hidePanel") {
        // Destroy WebView2 completely -> zero background Chromium process!
        g_panel.CloseAndRelease();
        return;
    }
    if (type == "pinHud") {
        g_panel.CloseAndRelease();
        g_userPinnedHud = true;
        SetHudVisible(true);
        return;
    }
    if (type == "selectSheet") {
        int idx = msg.num("idx", 0);
        if (idx >= 0 && idx < (int)g_sheets.size()) {
            g_st.selectedIdx = idx;
            g_st.pageIdx = 0;
            PushStateToPanel();
            if (g_hudVisible) RenderHud();
        }
        return;
    }
    if (type == "reorderSheets") {
        const JVal* arr = msg.get("order");
        if (arr && arr->type == JVal::Arr && !arr->a.empty()) {
            std::wstring curId = (!g_sheets.empty() && g_st.selectedIdx < (int)g_sheets.size())
                ? g_sheets[g_st.selectedIdx].id : L"";
            g_sheetOrder.clear();
            for (const auto& item : arr->a) {
                if (item.type == JVal::Str && !item.s.empty()) {
                    g_sheetOrder.push_back(ToLower(Utf8ToWide(item.s)));
                }
            }
            SaveStateIni();
            ReloadSheets(curId);
            PushStateToPanel();
        }
        return;
    }
    if (type == "selectPage") {
        int idx = msg.num("idx", 0);
        if (g_st.selectedIdx >= 0 && g_st.selectedIdx < (int)g_sheets.size()) {
            auto& pages = g_sheets[g_st.selectedIdx].pages;
            if (idx >= 0 && idx < (int)pages.size()) {
                g_st.pageIdx = idx;
                PushStateToPanel();
                if (g_hudVisible) RenderHud();
            }
        }
        return;
    }
    if (type == "setKey") {
        if (g_sheets.empty()) return;
        auto& sh = g_sheets[g_st.selectedIdx];
        if (sh.pages.empty()) sh.pages.push_back({ L"默认", {}, {} });
        auto& pg = sh.pages[(std::min)(g_st.pageIdx, (int)sh.pages.size() - 1)];
        std::wstring k = NormalizeKeyId(msg.wstr("key"));
        std::wstring v = Trim(msg.wstr("value"));
        if (v.empty()) pg.keymap.erase(k);
        else pg.keymap[k] = v;
        SaveSheetToMarkdown(sh);
        PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "listProcs") {
        auto list = ListRunningWindows();
        std::ostringstream os;
        os << "{\"type\":\"procs\",\"list\":[";
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) os << ",";
            os << "{\"title\":" << JsonEscapeW(list[i].title) << ",\"exe\":" << JsonEscapeW(list[i].exe) << "}";
        }
        os << "]}";
        g_panel.PostJson(os.str());
        return;
    }
    if (type == "createSheet") {
        std::wstring name = Trim(msg.wstr("name"));
        std::wstring proc = Trim(msg.wstr("process"));
        if (name.empty()) return;
        std::wstring slug;
        for (wchar_t c : name) {
            if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) slug.push_back((wchar_t)towlower(c));
            else if (c == L' ' || c == L'-' || c == L'_') slug.push_back(L'-');
        }
        if (slug.empty()) slug = L"game-" + std::to_wstring(GetTickCount());
        std::wstring baseSlug = slug;
        int suffix = 2;
        while (fs::exists(fs::path(g_sheetsDir + L"\\" + slug + L".md"))) {
            slug = baseSlug + L"-" + std::to_wstring(suffix++);
        }
        Sheet ns;
        ns.id = slug;
        ns.title = name;
        ns.path = g_sheetsDir + L"\\" + slug + L".md";
        if (!proc.empty()) {
            std::wstringstream ss(proc);
            std::wstring item;
            while (std::getline(ss, item, L',')) {
                item = Trim(item);
                if (!item.empty()) ns.processes.push_back(item);
            }
        }
        ns.pages.push_back({ L"默认", {}, {} });
        SaveSheetToMarkdown(ns);
        ReloadSheets(ns.id);
        PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "bindProcess") {
        if (g_sheets.empty()) return;
        auto& sh = g_sheets[g_st.selectedIdx];
        sh.processes.clear();
        std::wstring proc = Trim(msg.wstr("process"));
        std::wstringstream ss(proc);
        std::wstring item;
        while (std::getline(ss, item, L',')) {
            item = Trim(item);
            if (!item.empty()) sh.processes.push_back(item);
        }
        SaveSheetToMarkdown(sh);
        PushStateToPanel();
        return;
    }
    if (type == "addPage") {
        if (g_sheets.empty()) return;
        std::wstring name = Trim(msg.wstr("name"));
        if (name.empty()) return;
        auto& sh = g_sheets[g_st.selectedIdx];
        sh.pages.push_back({ name, {}, {} });
        g_st.pageIdx = (int)sh.pages.size() - 1;
        SaveSheetToMarkdown(sh);
        PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "addMove") {
        if (g_sheets.empty()) return;
        auto& sh = g_sheets[g_st.selectedIdx];
        if (sh.pages.empty()) sh.pages.push_back({ L"默认", {}, {} });
        auto& pg = sh.pages[(std::min)(g_st.pageIdx, (int)sh.pages.size() - 1)];
        std::wstring name = Trim(msg.wstr("name"));
        std::wstring cmd = Trim(msg.wstr("cmd"));
        std::wstring raw = L"- ";
        if (!name.empty() && !cmd.empty()) raw += L"**" + name + L"** — " + cmd;
        else raw += (!name.empty() ? name : cmd);
        pg.blocks.push_back({ BlockKind::ListItem, false, raw, { ParseInline(raw.substr(2)) } });
        SaveSheetToMarkdown(sh);
        PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "deleteBlock") {
        if (g_sheets.empty()) return;
        auto& sh = g_sheets[g_st.selectedIdx];
        if (sh.pages.empty()) return;
        auto& pg = sh.pages[(std::min)(g_st.pageIdx, (int)sh.pages.size() - 1)];
        int idx = msg.num("idx", -1);
        if (idx >= 0 && idx < (int)pg.blocks.size()) {
            pg.blocks.erase(pg.blocks.begin() + idx);
            SaveSheetToMarkdown(sh);
            PushStateToPanel();
            if (g_hudVisible) RenderHud();
        }
        return;
    }
    if (type == "deleteSheet") {
        if (g_sheets.size() <= 1) return;
        std::wstring path = g_sheets[g_st.selectedIdx].path;
        DeleteFileW(path.c_str());
        ReloadSheets();
        PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "setPref") {
        std::string k = msg.str("key");
        if (k == "hudStyle") g_st.hudStyle = msg.num("value", 0);
        else if (k == "kbLayout") g_st.kbLayout = msg.num("value", 68);
        else if (k == "panelAlpha") g_st.panelAlpha = (std::max)(45, (std::min)(98, msg.num("value", 78)));
        else if (k == "hudOpacity" && !g_sheets.empty()) {
            int pct = (std::max)(30, (std::min)(100, msg.num("value", 89)));
            g_st.posPrefs[g_sheets[g_st.selectedIdx].id].opacity = (std::max)(76, (std::min)(255, pct * 255 / 100));
        }
        else if (k == "watchAuto") g_st.watchAuto = msg.flag("value", false);
        else if (k == "peekKeyMode") g_st.peekKeyMode = msg.num("value", 0);
        else if (k == "unlockedMove") g_st.unlockedMove = msg.flag("value", false);
        SaveStateIni();
        if (k != "panelAlpha" && k != "hudOpacity") PushStateToPanel();
        if (g_hudVisible) RenderHud();
        return;
    }
    if (type == "openFolder") {
        ShellExecuteW(nullptr, L"open", g_sheetsDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
}

static void OpenMainPanel() {
    g_panel.onMessage = HandlePanelMessage;
    g_panel.onReady = []() { PushStateToPanel(); };
    g_panel.onClosed = []() {};
    g_panel.Open(g_hInst, LoadEmbeddedHtml(), 1180, 648);
}

static void ToggleMainPanel() {
    if (g_panel.IsOpen()) g_panel.CloseAndRelease();
    else OpenMainPanel();
}

// =========================================================================
// Command-line & Single-Instance IPC Processing
// =========================================================================
static void ProcessArgs(const std::vector<std::wstring>& args, bool fromIpc) {
    std::wstring reqSheet;
    std::wstring reqFollow;
    bool reqTray = false, reqToggle = false, reqQuit = false, reqWatch = false;
    int reqStyle = -1;
    int reqPeek = -1;

    for (size_t i = 0; i < args.size(); ++i) {
        std::wstring a = ToLower(args[i]);
        if ((a == L"--sheet" || a == L"-s") && i + 1 < args.size()) reqSheet = args[++i];
        else if (a == L"--follow" && i + 1 < args.size()) reqFollow = args[++i];
        else if (a == L"--tray") reqTray = true;
        else if (a == L"--toggle") reqToggle = true;
        else if (a == L"--quit") reqQuit = true;
        else if (a == L"--watch") reqWatch = true;
        else if (a == L"--used-only") reqStyle = 1;
        else if (a == L"--peek" && i + 1 < args.size()) {
            std::wstring p = ToLower(args[++i]);
            if (p == L"~" || p == L"tilde" || p == L"1") reqPeek = 1;
            else if (p == L"alt" || p == L"lalt" || p == L"2") reqPeek = 2;
            else if (p == L"caps" || p == L"capslock" || p == L"3") reqPeek = 3;
            else reqPeek = 0;
        }
    }

    if (reqQuit) {
        g_panel.CloseAndRelease();
        RemoveTrayIcon();
        PostQuitMessage(0);
        return;
    }
    if (reqStyle >= 0) g_st.hudStyle = reqStyle;
    if (reqPeek >= 0) g_st.peekKeyMode = reqPeek;
    if (reqWatch) g_st.watchAuto = true;

    if (!reqSheet.empty()) {
        ReloadSheets(reqSheet);
    }

    if (!reqFollow.empty()) {
        g_followExe = ToLower(reqFollow);
        g_followSeen = IsProcessRunning(g_followExe);
        g_followStartTick = GetTickCount();
        if (!fromIpc && g_mode != RunMode::Daemon) g_mode = RunMode::FollowExe;
        // Launching a game: close heavy editor panel if open and show ultra-light HUD cleanly
        if (g_panel.IsOpen()) g_panel.CloseAndRelease();
        g_userPinnedHud = true;
        SetHudVisible(g_st.peekKeyMode == 0);
        return;
    }

    if (reqToggle || (fromIpc && args.empty())) {
        ToggleMainPanel();
        return;
    }

    if (reqTray) {
        g_mode = RunMode::Daemon;
        EnsureTrayIcon();
        return;
    }

    if (!reqSheet.empty()) {
        g_userPinnedHud = true;
        SetHudVisible(true);
        return;
    }

    // Default launch (e.g. clicking Desktop Keyveil.lnk): Tray Daemon + Open sleek Main Panel
    g_mode = RunMode::Daemon;
    EnsureTrayIcon();
    OpenMainPanel();
}

// =========================================================================
// Periodic Tick: Hot-reload, Auto-switch, Follow-exe, Hold-to-Peek
// =========================================================================
static bool IsPeekKeyDown() {
    switch (g_st.peekKeyMode) {
        case 1: return (GetAsyncKeyState(VK_OEM_3) & 0x8000) != 0;
        case 2: return (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
        case 3: return (GetAsyncKeyState(VK_CAPITAL) & 0x8000) != 0;
        default: return false;
    }
}

static void HandleTick() {
    static DWORD lastSlow = 0;
    DWORD now = GetTickCount();

    // 1. Hold-to-Peek (70ms responsive poll)
    if (g_st.peekKeyMode > 0 && !g_panel.IsOpen()) {
        bool down = IsPeekKeyDown();
        if (down) {
            if (g_peekDownTick == 0) g_peekDownTick = now;
            DWORD delay = (g_st.peekKeyMode == 2) ? 160 : 0; // LAlt anti-AltTab debounce
            if (!g_peekActive && (now - g_peekDownTick) >= delay) {
                g_peekActive = true;
                SetHudVisible(true);
            }
        } else {
            g_peekDownTick = 0;
            if (g_peekActive) {
                g_peekActive = false;
                SetHudVisible(false);
            }
        }
    } else if (g_peekActive) {
        g_peekActive = false;
        g_peekDownTick = 0;
    }

    if (now - lastSlow < 700) return;
    lastSlow = now;

    // 2. External .md file hot-reload check
    if (!g_sheets.empty() && g_st.selectedIdx < (int)g_sheets.size()) {
        const auto& sh = g_sheets[g_st.selectedIdx];
        FILETIME ft = GetFileMTime(sh.path);
        if (CompareFileTime(&ft, &sh.lastWriteTime) != 0) {
            ReloadSheets(sh.id);
            PushStateToPanel();
            if (g_hudVisible) RenderHud();
        }
    }

    // 3. Follow game lifecycle
    if (!g_followExe.empty()) {
        bool running = IsProcessRunning(g_followExe);
        if (running) {
            g_followSeen = true;
        } else if (g_followSeen || (now - g_followStartTick > 45000)) {
            g_followExe.clear();
            g_followSeen = false;
            g_userPinnedHud = false;
            SetHudVisible(false);
            if (g_mode == RunMode::FollowExe) {
                RemoveTrayIcon();
                PostQuitMessage(0);
                return;
            }
        }
    }

    // 4. Auto-switch sheet based on foreground window process
    if (g_st.watchAuto && !g_panel.IsOpen()) {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg && GetWindowThreadProcessId(fg, &pid) && pid != GetCurrentProcessId()) {
            std::wstring exe = ToLower(GetProcessExeName(pid));
            if (!exe.empty()) {
                int matched = -1;
                for (size_t i = 0; i < g_sheets.size(); ++i) {
                    for (const auto& p : g_sheets[i].processes) {
                        if (ToLower(p) == exe) { matched = (int)i; break; }
                    }
                    if (matched >= 0) break;
                }
                if (matched >= 0) {
                    if (matched != g_st.selectedIdx) {
                        g_st.selectedIdx = matched;
                        g_st.pageIdx = 0;
                        if (g_st.peekKeyMode == 0) SetHudVisible(true);
                    } else if (!g_hudVisible && g_st.peekKeyMode == 0) {
                        SetHudVisible(true);
                    }
                } else if (!g_userPinnedHud && g_followExe.empty() && g_hudVisible && !g_peekActive) {
                    SetHudVisible(false);
                }
            }
        }
    }
}

// =========================================================================
// Tray Menu & HUD Window Procedure
// =========================================================================
static void ShowTrayMenu() {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_OPEN, g_panel.IsOpen() ? L"收起主面板 (Alt+/)" : L"打开 Keyveil 主面板 (Alt+/)");
    AppendMenuW(hMenu, MF_STRING | (g_hudVisible ? MF_CHECKED : 0), ID_TRAY_HUD, L"显示游戏角落浮层");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_STYLE, g_st.hudStyle == 0 ? L"切换浮层：浮空键帽 (F10)" : L"切换浮层：极简速查条 (F10)");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (g_st.watchAuto ? MF_CHECKED : 0), ID_TRAY_WATCH, L"自动识别游戏切键位");
    AppendMenuW(hMenu, MF_STRING | (g_st.unlockedMove ? MF_CHECKED : 0), ID_TRAY_UNLOCK, L"解锁拖拽浮层 (F8)");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_FOLDER, L"打开键位配置目录");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_QUIT, L"退出 Keyveil");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(g_hudHwnd);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_hudHwnd, nullptr);
    DestroyMenu(hMenu);
}

static LRESULT CALLBACK HudWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COPYDATA: {
            auto* cds = reinterpret_cast<COPYDATASTRUCT*>(lp);
            if (cds && cds->dwData == kCopyDataMagic) {
                std::wstring payload(reinterpret_cast<const wchar_t*>(cds->lpData), cds->cbData / sizeof(wchar_t));
                std::vector<std::wstring> args;
                std::wstringstream ss(payload);
                std::wstring tok;
                while (std::getline(ss, tok, L'\n')) {
                    if (!tok.empty()) args.push_back(tok);
                }
                ProcessArgs(args, true);
                return TRUE;
            }
            break;
        }
        case WM_TRAYICON:
            if (lp == WM_LBUTTONUP) ToggleMainPanel();
            else if (lp == WM_RBUTTONUP) ShowTrayMenu();
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_TRAY_OPEN: ToggleMainPanel(); break;
                case ID_TRAY_HUD:
                    g_userPinnedHud = !g_hudVisible;
                    SetHudVisible(!g_hudVisible);
                    break;
                case ID_TRAY_STYLE:
                    g_st.hudStyle = (g_st.hudStyle == 0) ? 1 : 0;
                    SaveStateIni();
                    PushStateToPanel();
                    if (g_hudVisible) RenderHud();
                    break;
                case ID_TRAY_WATCH:
                    g_st.watchAuto = !g_st.watchAuto;
                    SaveStateIni();
                    PushStateToPanel();
                    break;
                case ID_TRAY_UNLOCK:
                    g_st.unlockedMove = !g_st.unlockedMove;
                    PushStateToPanel();
                    if (g_hudVisible) RenderHud();
                    break;
                case ID_TRAY_FOLDER:
                    ShellExecuteW(nullptr, L"open", g_sheetsDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                case ID_TRAY_QUIT:
                    g_panel.CloseAndRelease();
                    RemoveTrayIcon();
                    PostQuitMessage(0);
                    break;
            }
            return 0;

        case WM_HOTKEY:
            if (wp == HK_TOGGLE_PANEL) {
                ToggleMainPanel();
            } else if (wp == HK_UNLOCK_MOVE) {
                g_st.unlockedMove = !g_st.unlockedMove;
                PushStateToPanel();
                if (g_hudVisible) RenderHud();
            } else if (wp == HK_NEXT_PAGE && !g_sheets.empty()) {
                auto& pages = g_sheets[g_st.selectedIdx].pages;
                if (pages.size() > 1) {
                    g_st.pageIdx = (g_st.pageIdx + 1) % (int)pages.size();
                    PushStateToPanel();
                    if (g_hudVisible) RenderHud();
                }
            } else if (wp == HK_TOGGLE_STYLE) {
                g_st.hudStyle = (g_st.hudStyle == 0) ? 1 : 0;
                SaveStateIni();
                PushStateToPanel();
                if (g_hudVisible) RenderHud();
            }
            return 0;

        case WM_LBUTTONDOWN:
            if (g_st.unlockedMove) {
                g_draggingHud = true;
                SetCapture(hwnd);
                POINT pt{}; GetCursorPos(&pt);
                RECT rc{}; GetWindowRect(hwnd, &rc);
                g_dragOffset = { pt.x - rc.left, pt.y - rc.top };
                return 0;
            }
            break;

        case WM_MOUSEMOVE:
            if (g_draggingHud && !g_sheets.empty()) {
                POINT pt{}; GetCursorPos(&pt);
                int nx = pt.x - g_dragOffset.x;
                int ny = pt.y - g_dragOffset.y;
                auto& pref = g_st.posPrefs[g_sheets[g_st.selectedIdx].id];
                pref.customPos = true;
                pref.x = nx;
                pref.y = ny;
                SetWindowPos(hwnd, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                return 0;
            }
            break;

        case WM_LBUTTONUP:
            if (g_draggingHud) {
                g_draggingHud = false;
                ReleaseCapture();
                SaveStateIni();
                return 0;
            }
            break;

        case WM_MOUSEWHEEL:
            if (g_st.unlockedMove && !g_sheets.empty()) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                auto& pref = g_st.posPrefs[g_sheets[g_st.selectedIdx].id];
                pref.opacity = (std::max)(80, (std::min)(255, pref.opacity + (delta > 0 ? 15 : -15)));
                SaveStateIni();
                RenderHud();
                PushStateToPanel();
                return 0;
            }
            break;

        case WM_TIMER:
            if (wp == kTimerTick) HandleTick();
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerTick);
            RemoveTrayIcon();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OleInitialize(nullptr);
    g_hInst = hInst;

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) args.push_back(argv[i]);
    if (argv) LocalFree(argv);

    // Single-instance handoff
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kHudClass, nullptr);
        if (existing) {
            std::wstring payload;
            for (const auto& a : args) payload += a + L"\n";
            COPYDATASTRUCT cds{};
            cds.dwData = kCopyDataMagic;
            cds.cbData = (DWORD)(payload.size() * sizeof(wchar_t));
            cds.lpData = payload.empty() ? nullptr : (PVOID)payload.data();
            SendMessageW(existing, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds));
        }
        if (hMutex) CloseHandle(hMutex);
        OleUninitialize();
        return 0;
    }

    g_sheetsDir = GetSheetsDir();
    g_stateIni = GetConfigDir() + L"\\keyveil.state.ini";
    LoadStateIni();
    ReloadSheets();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = HudWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kHudClass;
    RegisterClassExW(&wc);

    g_hudHwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        kHudClass, L"Keyveil HUD",
        WS_POPUP,
        0, 0, 10, 10,
        nullptr, nullptr, hInst, nullptr);

    RegisterHotKey(g_hudHwnd, HK_TOGGLE_PANEL, MOD_ALT, VK_OEM_2); // Alt+/
    RegisterHotKey(g_hudHwnd, HK_UNLOCK_MOVE,  0, VK_F8);
    RegisterHotKey(g_hudHwnd, HK_NEXT_PAGE,    0, VK_F9);
    RegisterHotKey(g_hudHwnd, HK_TOGGLE_STYLE, 0, VK_F10);
    SetTimer(g_hudHwnd, kTimerTick, 70, nullptr);

    ProcessArgs(args, false);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    g_panel.CloseAndRelease();
    g_hudRenderer.Release();
    UnregisterHotKey(g_hudHwnd, HK_TOGGLE_PANEL);
    UnregisterHotKey(g_hudHwnd, HK_UNLOCK_MOVE);
    UnregisterHotKey(g_hudHwnd, HK_NEXT_PAGE);
    UnregisterHotKey(g_hudHwnd, HK_TOGGLE_STYLE);
    if (hMutex) CloseHandle(hMutex);
    OleUninitialize();
    return 0;
}
