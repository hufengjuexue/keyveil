#pragma once
#include <windows.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <algorithm>
#include "md_parser.hpp"

namespace keyveil {

struct RunningWinProc {
    std::wstring exeName;
    std::wstring title;
};

inline std::vector<RunningWinProc> EnumRunningGameProcs() {
    struct Ctx { std::vector<RunningWinProc> list; };
    Ctx ctx;
    EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(hw)) return TRUE;
        int len = GetWindowTextLengthW(hw);
        if (len <= 0) return TRUE;
        wchar_t title[256]{};
        GetWindowTextW(hw, title, 256);
        DWORD pid = 0;
        GetWindowThreadProcessId(hw, &pid);
        if (!pid) return TRUE;
        HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!hp) return TRUE;
        wchar_t path[MAX_PATH]{};
        DWORD sz = MAX_PATH;
        if (QueryFullProcessImageNameW(hp, 0, path, &sz)) {
            const wchar_t* sl = wcsrchr(path, L'\\');
            std::wstring exe = sl ? sl + 1 : path;
            std::wstring low = ToLower(exe);
            if (low != L"keyveil.exe" && low != L"explorer.exe" && low != L"textinputhost.exe" &&
                low != L"applicationframehost.exe" && low != L"shellexperiencehost.exe" &&
                low != L"systemsettings.exe" && low != L"searchhost.exe") {
                auto* c = (Ctx*)lp;
                bool dup = false;
                for (const auto& item : c->list) {
                    if (ToLower(item.exeName) == low) { dup = true; break; }
                }
                if (!dup) c->list.push_back({exe, title});
            }
        }
        CloseHandle(hp);
        return TRUE;
    }, (LPARAM)&ctx);
    return ctx.list;
}

inline std::wstring BrowseForExe(HWND owner) {
    wchar_t fileBuf[MAX_PATH]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"可执行程序 (*.exe)\0*.exe\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        const wchar_t* sl = wcsrchr(fileBuf, L'\\');
        return sl ? sl + 1 : fileBuf;
    }
    return L"";
}

namespace detail {
inline HBRUSH& BgBrush() { static HBRUSH b = CreateSolidBrush(RGB(28, 22, 38)); return b; }
inline HBRUSH& EditBrush() { static HBRUSH b = CreateSolidBrush(RGB(44, 35, 58)); return b; }
inline HFONT GetUiFont() {
    static HFONT f = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    return f;
}
inline HFONT GetBoldFont() {
    static HFONT f = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    return f;
}
inline HWND MakeCtrl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id, bool bold = false) {
    HWND hw = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(hw, WM_SETFONT, (WPARAM)(bold ? GetBoldFont() : GetUiFont()), TRUE);
    return hw;
}
} // namespace detail

struct SimpleDlgState {
    bool done = false;
    bool accepted = false;
    bool cleared = false;
    int action = 0; // custom button actions
    HWND edit1 = nullptr;
    HWND edit2 = nullptr;
    HWND list1 = nullptr;
    std::wstring val1;
    std::wstring val2;
    std::vector<RunningWinProc> procs;
};

inline LRESULT CALLBACK ModalDlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = (SimpleDlgState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CTLCOLORDLG:
        return (LRESULT)detail::BgBrush();
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, RGB(236, 228, 245));
        SetBkColor(hdc, RGB(28, 22, 38));
        return (LRESULT)detail::BgBrush();
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, RGB(255, 244, 214));
        SetBkColor(hdc, RGB(44, 35, 58));
        return (LRESULT)detail::EditBrush();
    }
    case WM_COMMAND:
        if (!st) break;
        if (LOWORD(wp) == IDOK) {
            if (st->edit1) {
                wchar_t buf[512]{};
                GetWindowTextW(st->edit1, buf, 512);
                st->val1 = Trim(buf);
            }
            if (st->edit2) {
                wchar_t buf[512]{};
                GetWindowTextW(st->edit2, buf, 512);
                st->val2 = Trim(buf);
            }
            st->accepted = true;
            st->done = true;
            return 0;
        } else if (LOWORD(wp) == IDCANCEL) {
            st->accepted = false;
            st->done = true;
            return 0;
        } else if (LOWORD(wp) == 1001) { // Clear button
            st->cleared = true;
            st->accepted = true;
            st->done = true;
            return 0;
        } else if (LOWORD(wp) == 1002) { // Browse .exe
            std::wstring exe = BrowseForExe(hwnd);
            if (!exe.empty() && st->edit2) {
                wchar_t buf[512]{};
                GetWindowTextW(st->edit2, buf, 512);
                std::wstring cur = Trim(buf);
                if (!cur.empty() && ToLower(cur).find(ToLower(exe)) == std::wstring::npos) {
                    cur += L", " + exe;
                } else if (cur.empty()) {
                    cur = exe;
                }
                SetWindowTextW(st->edit2, cur.c_str());
            }
            return 0;
        } else if (LOWORD(wp) == 1003 && HIWORD(wp) == LBN_SELCHANGE) {
            int sel = (int)SendMessageW(st->list1, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < (int)st->procs.size() && st->edit2) {
                SetWindowTextW(st->edit2, st->procs[sel].exeName.c_str());
                if (st->edit1) {
                    wchar_t curT[256]{};
                    GetWindowTextW(st->edit1, curT, 256);
                    if (Trim(curT).empty()) {
                        SetWindowTextW(st->edit1, st->procs[sel].title.c_str());
                    }
                }
            }
            return 0;
        } else if (LOWORD(wp) >= 2000 && LOWORD(wp) < 2030 && st->edit2) {
            static const wchar_t* kToks[] = {
                L":up: ", L":down: ", L":back: ", L":fwd: ", L":df: ", L":db: ", L"+ ",
                L":lp: ", L":mp: ", L":hp: ", L":lk: ", L":mk: ", L":hk: "
            };
            int idx = LOWORD(wp) - 2000;
            if (idx >= 0 && idx < 13) {
                SendMessageW(st->edit2, EM_REPLACESEL, TRUE, (LPARAM)kToks[idx]);
                SetFocus(st->edit2);
            }
            return 0;
        }
        break;
    case WM_CLOSE:
        if (st) { st->accepted = false; st->done = true; }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

inline void EnsureDlgClass() {
    static bool reg = false;
    if (reg) return;
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = ModalDlgProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = detail::BgBrush();
    wc.lpszClassName = L"KeyveilModalDialogClass";
    RegisterClassExW(&wc);
    reg = true;
}

inline void RunModalLoop(HWND dlg, HWND parent, SimpleDlgState& st) {
    EnableWindow(parent, FALSE);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
    if (st.edit1) {
        SetFocus(st.edit1);
        SendMessageW(st.edit1, EM_SETSEL, 0, -1);
    }
    MSG msg;
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && GetFocus() != st.list1) {
            SendMessageW(dlg, WM_COMMAND, IDOK, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    DestroyWindow(dlg);
    SetForegroundWindow(parent);
}

inline HWND CreateCenteredDlg(HWND parent, const wchar_t* title, int w, int h, SimpleDlgState& st) {
    EnsureDlgClass();
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    HWND dlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"KeyveilModalDialogClass", title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU, (sw - w) / 2, (sh - h) / 2, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(dlg, GWLP_USERDATA, (LONG_PTR)&st);
    return dlg;
}

// 1. Edit single key binding
inline bool ShowKeyEditDialog(HWND parent, const std::wstring& keyDisp, const std::wstring& curDesc, std::wstring& outDesc) {
    SimpleDlgState st;
    std::wstring title = L"设置按键 [" + keyDisp + L"]";
    HWND dlg = CreateCenteredDlg(parent, title.c_str(), 360, 170, st);
    detail::MakeCtrl(dlg, L"STATIC", (L"按键 " + keyDisp + L" 的功能说明（留空或点清除即解绑）：").c_str(), 0, 16, 14, 320, 22, 0);
    st.edit1 = detail::MakeCtrl(dlg, L"EDIT", curDesc.c_str(), WS_BORDER | ES_AUTOHSCROLL, 16, 42, 314, 28, 101);
    detail::MakeCtrl(dlg, L"BUTTON", L"保存 (Enter)", BS_DEFPUSHBUTTON, 16, 86, 105, 30, IDOK, true);
    detail::MakeCtrl(dlg, L"BUTTON", L"清除绑定", 0, 130, 86, 95, 30, 1001);
    detail::MakeCtrl(dlg, L"BUTTON", L"取消", 0, 235, 86, 95, 30, IDCANCEL);
    RunModalLoop(dlg, parent, st);
    if (!st.accepted) return false;
    outDesc = st.cleared ? L"" : st.val1;
    return true;
}

// 2. Bind process / create new game sheet
inline bool ShowProcessOrNewDialog(HWND parent, bool isNew, const std::wstring& curTitle, const std::wstring& curProcs, std::wstring& outTitle, std::wstring& outProcs) {
    SimpleDlgState st;
    st.procs = EnumRunningGameProcs();
    HWND dlg = CreateCenteredDlg(parent, isNew ? L"新建游戏卡片 (所见即所得)" : L"绑定自动切换的游戏进程", 470, 390, st);
    detail::MakeCtrl(dlg, L"STATIC", L"游戏/卡片标题：", 0, 16, 14, 150, 20, 0, true);
    st.edit1 = detail::MakeCtrl(dlg, L"EDIT", curTitle.c_str(), WS_BORDER | ES_AUTOHSCROLL, 16, 36, 422, 26, 101);
    detail::MakeCtrl(dlg, L"STATIC", L"自动关联进程 (.exe，多个用逗号隔开，切到该游戏时自动弹出)：", 0, 16, 72, 422, 20, 0, true);
    st.edit2 = detail::MakeCtrl(dlg, L"EDIT", curProcs.c_str(), WS_BORDER | ES_AUTOHSCROLL, 16, 94, 326, 26, 102);
    detail::MakeCtrl(dlg, L"BUTTON", L"浏览 .exe", 0, 350, 94, 88, 26, 1002);
    detail::MakeCtrl(dlg, L"STATIC", L"或从当前运行中的窗口一键点选：", 0, 16, 130, 300, 20, 0);
    st.list1 = detail::MakeCtrl(dlg, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY, 16, 152, 422, 145, 1003);
    for (const auto& p : st.procs) {
        std::wstring line = p.exeName + L"  —  " + p.title;
        SendMessageW(st.list1, LB_ADDSTRING, 0, (LPARAM)line.c_str());
    }
    detail::MakeCtrl(dlg, L"BUTTON", isNew ? L"创建卡片" : L"保存绑定", BS_DEFPUSHBUTTON, 224, 310, 104, 30, IDOK, true);
    detail::MakeCtrl(dlg, L"BUTTON", L"取消", 0, 338, 310, 100, 30, IDCANCEL);
    RunModalLoop(dlg, parent, st);
    if (!st.accepted || (isNew && st.val1.empty())) return false;
    outTitle = st.val1;
    outProcs = st.val2;
    return true;
}

// 3. Add new scene/page name
inline bool ShowPromptTextDialog(HWND parent, const wchar_t* caption, const wchar_t* label, const std::wstring& defVal, std::wstring& outText) {
    SimpleDlgState st;
    HWND dlg = CreateCenteredDlg(parent, caption, 360, 165, st);
    detail::MakeCtrl(dlg, L"STATIC", label, 0, 16, 14, 320, 22, 0);
    st.edit1 = detail::MakeCtrl(dlg, L"EDIT", defVal.c_str(), WS_BORDER | ES_AUTOHSCROLL, 16, 40, 314, 28, 101);
    detail::MakeCtrl(dlg, L"BUTTON", L"确定", BS_DEFPUSHBUTTON, 120, 82, 100, 30, IDOK, true);
    detail::MakeCtrl(dlg, L"BUTTON", L"取消", 0, 230, 82, 100, 30, IDCANCEL);
    RunModalLoop(dlg, parent, st);
    if (!st.accepted || st.val1.empty()) return false;
    outText = st.val1;
    return true;
}

// 4. Visual combo/note builder
inline bool ShowAddMoveDialog(HWND parent, std::wstring& outMarkdownLine) {
    SimpleDlgState st;
    HWND dlg = CreateCenteredDlg(parent, L"添加出招 / 快捷操作说明", 470, 240, st);
    detail::MakeCtrl(dlg, L"STATIC", L"招式 / 操作名称（例如：波动拳、破防连段）：", 0, 16, 12, 420, 20, 0, true);
    st.edit1 = detail::MakeCtrl(dlg, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 16, 34, 422, 26, 101);
    detail::MakeCtrl(dlg, L"STATIC", L"按键指令或说明（可点击下方图标一键拼出，或用 `键位`）：", 0, 16, 68, 420, 20, 0, true);
    st.edit2 = detail::MakeCtrl(dlg, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 16, 90, 422, 26, 102);

    const wchar_t* btnNames[] = { L"↑", L"↓", L"←", L"→", L"↘", L"↙", L"+", L"LP", L"MP", L"HP", L"LK", L"MK", L"HK" };
    int bx = 16;
    for (int i = 0; i < 13; ++i) {
        int bw = (i < 7) ? 28 : 34;
        detail::MakeCtrl(dlg, L"BUTTON", btnNames[i], 0, bx, 124, bw, 26, 2000 + i);
        bx += bw + 4;
    }

    detail::MakeCtrl(dlg, L"BUTTON", L"添加到当前页", BS_DEFPUSHBUTTON, 218, 164, 114, 30, IDOK, true);
    detail::MakeCtrl(dlg, L"BUTTON", L"取消", 0, 340, 164, 98, 30, IDCANCEL);
    RunModalLoop(dlg, parent, st);
    if (!st.accepted || st.val1.empty() || st.val2.empty()) return false;
    outMarkdownLine = L"- **" + st.val1 + L"** — " + st.val2;
    return true;
}

} // namespace keyveil
