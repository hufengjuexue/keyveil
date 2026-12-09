#pragma once
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <windows.h>

namespace keyveil {

enum class InlineKind {
    Text,
    Bold,
    Code,       // `key` -> keycap pill
    Arrow,      // :up: :down: :back: :fwd: :uf: :ub: :df: :db:
    Punch,      // :fp: :bp: :lp: :mp: :hp: :punch:
    Kick        // :fk: :bk: :lk: :mk: :hk: :kick:
};

struct InlineSpan {
    InlineKind kind = InlineKind::Text;
    std::wstring text;
    float angleDeg = 0.0f;
};

enum class BlockKind {
    H1,
    H2,
    H3,
    Paragraph,
    ListItem,
    TableRow,
    Divider
};

struct Block {
    BlockKind kind = BlockKind::Paragraph;
    bool isTableHeader = false;
    std::wstring rawLine; // preserved for clean round-trip saving
    std::vector<std::vector<InlineSpan>> cells;
};

struct SheetPage {
    std::wstring name; // e.g. L"默认", L"步行", L"载具"
    std::map<std::wstring, std::wstring> keymap;
    std::vector<Block> blocks;
};

struct Sheet {
    std::wstring id;
    std::wstring path;
    std::wstring title;
    std::vector<std::wstring> processes;
    std::wstring position = L"bottom-right";
    int width = 520;
    std::vector<SheetPage> pages;
    FILETIME lastWriteTime{};
};

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &out[0], n, nullptr, nullptr);
    return out;
}

inline std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

inline std::wstring ToLower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

inline std::wstring NormalizeKeyId(const std::wstring& raw) {
    std::wstring k = ToLower(Trim(raw));
    static const std::map<std::wstring, std::wstring> kAliases = {
        {L"lshift", L"shift"}, {L"leftshift", L"shift"},
        {L"lctrl", L"ctrl"}, {L"leftctrl", L"ctrl"}, {L"control", L"ctrl"},
        {L"lalt", L"alt"}, {L"leftalt", L"alt"},
        {L"空格", L"space"}, {L"spacebar", L"space"},
        {L"左键", L"mouseleft"}, {L"lmb", L"mouseleft"}, {L"mouse1", L"mouseleft"}, {L"leftclick", L"mouseleft"},
        {L"右键", L"mouseright"}, {L"rmb", L"mouseright"}, {L"mouse2", L"mouseright"}, {L"rightclick", L"mouseright"},
        {L"中键", L"mousemiddle"}, {L"mmb", L"mousemiddle"}, {L"mouse3", L"mousemiddle"}, {L"wheel", L"mousemiddle"}, {L"滚轮", L"mousemiddle"},
        {L"侧键后", L"mouseside1"}, {L"侧后", L"mouseside1"}, {L"xbutton1", L"mouseside1"}, {L"mouse4", L"mouseside1"}, {L"mouseback", L"mouseside1"},
        {L"侧键前", L"mouseside2"}, {L"侧前", L"mouseside2"}, {L"xbutton2", L"mouseside2"}, {L"mouse5", L"mouseside2"}, {L"mouseforward", L"mouseside2"},
        {L"lbracket", L"["}, {L"oemopenbrackets", L"["},
        {L"rbracket", L"]"}, {L"oemclosebrackets", L"]"},
        {L"back", L"backspace"}, {L"bs", L"backspace"}, {L"return", L"enter"},
        {L"rshift", L"rshift"}, {L"rightshift", L"rshift"},
        {L"rctrl", L"rctrl"}, {L"rightctrl", L"rctrl"},
        {L"ralt", L"ralt"}, {L"rightalt", L"ralt"},
        {L"lwin", L"win"}, {L"super", L"win"}, {L"meta", L"win"},
        {L"delete", L"del"}, {L"pageup", L"pgup"}, {L"pagedown", L"pgdn"},
        {L"printscreen", L"prtsc"}, {L"prt", L"prtsc"}, {L"pau", L"pause"},
        {L"tilde", L"`"}, {L"grave", L"`"},
        {L"minus", L"-"}, {L"equal", L"="}, {L"equals", L"="},
        {L"backslash", L"\\"}, {L"semicolon", L";"}, {L"quote", L"'"},
        {L"comma", L","}, {L"period", L"."}, {L"slash", L"/"},
        {L"arrowup", L"up"}, {L"arrowdown", L"down"}, {L"arrowleft", L"left"}, {L"arrowright", L"right"},
        // Gamepad aliases
        {L"a", L"a"}, {L"pad_a", L"pada"}, {L"手柄a", L"pada"},
        {L"pad_b", L"padb"}, {L"手柄b", L"padb"},
        {L"pad_x", L"padx"}, {L"手柄x", L"padx"},
        {L"pad_y", L"pady"}, {L"手柄y", L"pady"},
        {L"lb", L"padlb"}, {L"l1", L"padlb"}, {L"pad_lb", L"padlb"},
        {L"rb", L"padrb"}, {L"r1", L"padrb"}, {L"pad_rb", L"padrb"},
        {L"lt", L"padlt"}, {L"l2", L"padlt"}, {L"pad_lt", L"padlt"},
        {L"rt", L"padrt"}, {L"r2", L"padrt"}, {L"pad_rt", L"padrt"},
        {L"l3", L"padl3"}, {L"ls", L"padl3"}, {L"pad_l3", L"padl3"},
        {L"r3", L"padr3"}, {L"rs", L"padr3"}, {L"pad_r3", L"padr3"},
        {L"dpad", L"paddpad"}, {L"十字键", L"paddpad"}, {L"pad_dpad", L"paddpad"},
        {L"start", L"padstart"}, {L"pad_start", L"padstart"},
        {L"select", L"padback"}, {L"view", L"padback"}, {L"pad_back", L"padback"}
    };
    auto it = kAliases.find(k);
    return (it != kAliases.end()) ? it->second : k;
}

inline std::wstring KeyIdToDisplayName(const std::wstring& id) {
    static const std::map<std::wstring, std::wstring> kDisp = {
        {L"mouseleft", L"MouseLeft"}, {L"mouseright", L"MouseRight"}, {L"mousemiddle", L"MouseMiddle"},
        {L"mouseside1", L"MouseSide1"}, {L"mouseside2", L"MouseSide2"},
        {L"pada", L"PadA"}, {L"padb", L"PadB"}, {L"padx", L"PadX"}, {L"pady", L"PadY"},
        {L"padlb", L"PadLB"}, {L"padrb", L"PadRB"}, {L"padlt", L"PadLT"}, {L"padrt", L"PadRT"},
        {L"padl3", L"PadL3"}, {L"padr3", L"PadR3"}, {L"paddpad", L"PadDPad"},
        {L"padstart", L"PadStart"}, {L"padback", L"PadBack"},
        {L"esc", L"Esc"}, {L"tab", L"Tab"}, {L"caps", L"Caps"}, {L"shift", L"Shift"},
        {L"rshift", L"RShift"}, {L"ctrl", L"Ctrl"}, {L"rctrl", L"RCtrl"},
        {L"alt", L"Alt"}, {L"ralt", L"RAlt"}, {L"win", L"Win"}, {L"fn", L"Fn"},
        {L"space", L"Space"}, {L"backspace", L"Backspace"}, {L"enter", L"Enter"},
        {L"del", L"Del"}, {L"home", L"Home"}, {L"pgup", L"PgUp"}, {L"pgdn", L"PgDn"}, {L"end", L"End"},
        {L"prtsc", L"PrtSc"}, {L"pause", L"Pause"}, {L"=", L"Equal"},
        {L"up", L"Up"}, {L"down", L"Down"}, {L"left", L"Left"}, {L"right", L"Right"},
        {L"f1", L"F1"}, {L"f2", L"F2"}, {L"f3", L"F3"}, {L"f4", L"F4"}, {L"f5", L"F5"}, {L"f6", L"F6"},
        {L"f7", L"F7"}, {L"f8", L"F8"}, {L"f9", L"F9"}, {L"f10", L"F10"}, {L"f11", L"F11"}, {L"f12", L"F12"}
    };
    auto it = kDisp.find(id);
    if (it != kDisp.end()) return it->second;
    if (id.size() == 1 && id[0] >= L'a' && id[0] <= L'z') {
        std::wstring u = id;
        u[0] = (wchar_t)towupper(u[0]);
        return u;
    }
    return id;
}

inline bool TryMatchToken(const std::wstring& name, InlineSpan& out) {
    static const std::map<std::wstring, float> kArrows = {
        {L"fwd", 0.0f}, {L"right", 0.0f},
        {L"df", 45.0f},
        {L"down", 90.0f},
        {L"db", 135.0f},
        {L"back", 180.0f}, {L"left", 180.0f},
        {L"ub", -135.0f},
        {L"up", -90.0f},
        {L"uf", -45.0f}
    };
    auto itA = kArrows.find(name);
    if (itA != kArrows.end()) {
        out = {InlineKind::Arrow, name, itA->second};
        return true;
    }
    static const std::map<std::wstring, std::wstring> kPunches = {
        {L"fp", L"FP"}, {L"bp", L"BP"}, {L"lp", L"LP"}, {L"mp", L"MP"}, {L"hp", L"HP"}, {L"punch", L"P"}
    };
    auto itP = kPunches.find(name);
    if (itP != kPunches.end()) {
        out = {InlineKind::Punch, itP->second, 0.0f};
        return true;
    }
    static const std::map<std::wstring, std::wstring> kKicks = {
        {L"fk", L"FK"}, {L"bk", L"BK"}, {L"lk", L"LK"}, {L"mk", L"MK"}, {L"hk", L"HK"}, {L"kick", L"K"}
    };
    auto itK = kKicks.find(name);
    if (itK != kKicks.end()) {
        out = {InlineKind::Kick, itK->second, 0.0f};
        return true;
    }
    return false;
}

inline void AppendTextWithTokens(const std::wstring& text, InlineKind baseKind, std::vector<InlineSpan>& out) {
    if (baseKind == InlineKind::Code) {
        if (!text.empty()) out.push_back({InlineKind::Code, text, 0.0f});
        return;
    }
    size_t cursor = 0, scan = 0;
    while (scan < text.size()) {
        size_t open = text.find(L':', scan);
        if (open == std::wstring::npos) break;
        size_t close = text.find(L':', open + 1);
        if (close == std::wstring::npos) break;
        std::wstring tokName = ToLower(text.substr(open + 1, close - open - 1));
        InlineSpan tokSpan;
        if (TryMatchToken(tokName, tokSpan)) {
            if (cursor < open) out.push_back({baseKind, text.substr(cursor, open - cursor), 0.0f});
            out.push_back(tokSpan);
            scan = close + 1;
            cursor = scan;
        } else {
            scan = open + 1;
        }
    }
    if (cursor < text.size()) out.push_back({baseKind, text.substr(cursor), 0.0f});
}

inline std::vector<InlineSpan> ParseInline(const std::wstring& src) {
    std::vector<InlineSpan> out;
    size_t i = 0;
    std::wstring buf;
    auto flushBuf = [&]() {
        if (!buf.empty()) {
            AppendTextWithTokens(buf, InlineKind::Text, out);
            buf.clear();
        }
    };
    while (i < src.size()) {
        if (src[i] == L'`') {
            size_t end = src.find(L'`', i + 1);
            if (end != std::wstring::npos) {
                flushBuf();
                AppendTextWithTokens(src.substr(i + 1, end - i - 1), InlineKind::Code, out);
                i = end + 1;
                continue;
            }
        }
        if (i + 1 < src.size() && src[i] == L'*' && src[i + 1] == L'*') {
            size_t end = src.find(L"**", i + 2);
            if (end != std::wstring::npos) {
                flushBuf();
                AppendTextWithTokens(src.substr(i + 2, end - i - 2), InlineKind::Bold, out);
                i = end + 2;
                continue;
            }
        }
        buf.push_back(src[i]);
        ++i;
    }
    flushBuf();
    return out;
}

inline bool IsTableSeparator(const std::wstring& line) {
    if (line.find(L'|') == std::wstring::npos) return false;
    for (wchar_t c : line) {
        if (c != L'|' && c != L'-' && c != L':' && c != L' ' && c != L'\t') return false;
    }
    return line.find(L'-') != std::wstring::npos;
}

inline std::vector<std::wstring> SplitTableCells(const std::wstring& line) {
    std::wstring s = Trim(line);
    if (!s.empty() && s.front() == L'|') s.erase(s.begin());
    if (!s.empty() && s.back() == L'|') s.pop_back();
    std::vector<std::wstring> cells;
    std::wstring cur;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\\' && i + 1 < s.size() && s[i + 1] == L'|') {
            cur.push_back(L'|');
            ++i;
        } else if (s[i] == L'|') {
            cells.push_back(Trim(cur));
            cur.clear();
        } else {
            cur.push_back(s[i]);
        }
    }
    cells.push_back(Trim(cur));
    return cells;
}

inline FILETIME GetFileMTime(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return fad.ftLastWriteTime;
    }
    return FILETIME{};
}

inline Sheet ParseMarkdownFile(const std::wstring& path) {
    Sheet sheet;
    sheet.path = path;
    sheet.lastWriteTime = GetFileMTime(path);
    size_t sl = path.find_last_of(L"\\/");
    std::wstring fn = (sl == std::wstring::npos) ? path : path.substr(sl + 1);
    size_t dot = fn.find_last_of(L'.');
    sheet.id = (dot == std::wstring::npos) ? fn : fn.substr(0, dot);

    std::ifstream fin(std::filesystem::path(path), std::ios::binary);
    if (!fin) {
        sheet.title = sheet.id;
        sheet.pages.push_back({L"默认", {}, {}});
        return sheet;
    }
    std::string raw((std::istreambuf_iterator<char>(fin)), std::istreambuf_iterator<char>());
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) {
        raw.erase(0, 3);
    }
    std::wstring wtext = Utf8ToWide(raw);

    std::wstringstream ss(wtext);
    std::vector<std::wstring> lines;
    std::wstring ln;
    while (std::getline(ss, ln)) {
        if (!ln.empty() && ln.back() == L'\r') ln.pop_back();
        lines.push_back(ln);
    }

    size_t idx = 0;
    if (!lines.empty() && Trim(lines[0]) == L"---") {
        size_t endFm = 1;
        while (endFm < lines.size() && Trim(lines[endFm]) != L"---") ++endFm;
        if (endFm < lines.size()) {
            for (size_t k = 1; k < endFm; ++k) {
                std::wstring t = Trim(lines[k]);
                size_t col = t.find(L':');
                if (col == std::wstring::npos) continue;
                std::wstring key = ToLower(Trim(t.substr(0, col)));
                std::wstring val = Trim(t.substr(col + 1));
                if (key == L"title" && !val.empty()) {
                    sheet.title = val;
                } else if (key == L"position" && !val.empty()) {
                    sheet.position = ToLower(val);
                } else if (key == L"width" && !val.empty()) {
                    try { sheet.width = (std::max)(340, (std::min)(860, std::stoi(val))); } catch (...) {}
                } else if (key == L"process" && !val.empty()) {
                    std::wstringstream pss(val);
                    std::wstring p;
                    while (std::getline(pss, p, L',')) {
                        p = ToLower(Trim(p));
                        if (!p.empty()) sheet.processes.push_back(p);
                    }
                }
            }
            idx = endFm + 1;
        }
    }

    sheet.pages.push_back({L"默认", {}, {}});
    SheetPage* curPage = &sheet.pages.back();

    bool inTable = false;
    bool inCodeFence = false;
    bool inKeymapFence = false;
    for (; idx < lines.size(); ++idx) {
        std::wstring t = Trim(lines[idx]);
        // Multi-scene page delimiter: === Page Name ===
        if (!inCodeFence && !inKeymapFence && t.size() >= 6 && t.rfind(L"===", 0) == 0 && t.rfind(L"===") == t.size() - 3) {
            std::wstring pName = Trim(t.substr(3, t.size() - 6));
            if (pName.empty()) pName = L"场景 " + std::to_wstring(sheet.pages.size() + 1);
            bool onlyH1OrEmpty = curPage->keymap.empty() &&
                (curPage->blocks.empty() || (curPage->blocks.size() == 1 && curPage->blocks[0].kind == BlockKind::H1));
            if (onlyH1OrEmpty && sheet.pages.size() == 1 && curPage->name == L"默认") {
                curPage->name = pName;
            } else {
                sheet.pages.push_back({pName, {}, {}});
                curPage = &sheet.pages.back();
            }
            inTable = false;
            continue;
        }
        if (t.rfind(L"```", 0) == 0) {
            std::wstring lang = ToLower(Trim(t.substr(3)));
            if (!inCodeFence && !inKeymapFence) {
                if (lang == L"keymap") inKeymapFence = true;
                else inCodeFence = true;
            } else {
                inCodeFence = false;
                inKeymapFence = false;
            }
            inTable = false;
            continue;
        }
        if (inKeymapFence) {
            if (t.empty() || t[0] == L'#') continue;
            size_t eq = t.find(L" = ");
            size_t sepLen = 3;
            if (eq == std::wstring::npos) {
                eq = (t[0] == L'=') ? t.find(L'=', 1) : t.find(L'=');
                sepLen = 1;
            }
            if (eq != std::wstring::npos) {
                std::wstring k = NormalizeKeyId(t.substr(0, eq));
                std::wstring v = Trim(t.substr(eq + sepLen));
                if (!k.empty() && !v.empty()) curPage->keymap[k] = v;
            }
            continue;
        }
        if (inCodeFence) {
            Block b;
            b.kind = BlockKind::Paragraph;
            b.rawLine = lines[idx];
            b.cells.push_back({{InlineKind::Code, lines[idx], 0.0f}});
            curPage->blocks.push_back(b);
            continue;
        }
        if (t.empty()) {
            inTable = false;
            continue;
        }
        if (t == L"---" || t == L"***") {
            inTable = false;
            curPage->blocks.push_back({BlockKind::Divider, false, t, {}});
            continue;
        }
        if (t.rfind(L"# ", 0) == 0) {
            inTable = false;
            std::wstring h = Trim(t.substr(2));
            if (sheet.title.empty()) sheet.title = h;
            curPage->blocks.push_back({BlockKind::H1, false, t, {ParseInline(h)}});
            continue;
        }
        if (t.rfind(L"## ", 0) == 0) {
            inTable = false;
            curPage->blocks.push_back({BlockKind::H2, false, t, {ParseInline(Trim(t.substr(3)))}});
            continue;
        }
        if (t.rfind(L"### ", 0) == 0) {
            inTable = false;
            curPage->blocks.push_back({BlockKind::H3, false, t, {ParseInline(Trim(t.substr(4)))}});
            continue;
        }
        if (t.front() == L'|') {
            if (IsTableSeparator(t)) continue;
            Block b;
            b.kind = BlockKind::TableRow;
            b.rawLine = t;
            b.isTableHeader = !inTable && (idx + 1 < lines.size() && IsTableSeparator(Trim(lines[idx + 1])));
            inTable = true;
            for (const auto& cell : SplitTableCells(t)) {
                b.cells.push_back(ParseInline(cell));
            }
            curPage->blocks.push_back(b);
            continue;
        }
        inTable = false;
        if ((t.rfind(L"- ", 0) == 0) || (t.rfind(L"* ", 0) == 0)) {
            curPage->blocks.push_back({BlockKind::ListItem, false, t, {ParseInline(Trim(t.substr(2)))}});
            continue;
        }
        curPage->blocks.push_back({BlockKind::Paragraph, false, t, {ParseInline(t)}});
    }

    if (sheet.title.empty()) sheet.title = sheet.id;
    return sheet;
}

inline bool SaveSheetToMarkdown(Sheet& sheet) {
    if (sheet.path.empty()) return false;
    std::wstringstream out;
    out << L"---\n";
    out << L"title: " << (sheet.title.empty() ? sheet.id : sheet.title) << L"\n";
    if (!sheet.processes.empty()) {
        out << L"process: ";
        for (size_t i = 0; i < sheet.processes.size(); ++i) {
            if (i > 0) out << L", ";
            out << sheet.processes[i];
        }
        out << L"\n";
    }
    out << L"position: " << (sheet.position.empty() ? L"bottom-right" : sheet.position) << L"\n";
    out << L"width: " << sheet.width << L"\n";
    out << L"---\n\n";
    out << L"# " << (sheet.title.empty() ? sheet.id : sheet.title) << L"\n\n";

    bool multiPage = (sheet.pages.size() > 1 || (sheet.pages.size() == 1 && sheet.pages[0].name != L"默认"));
    for (size_t p = 0; p < sheet.pages.size(); ++p) {
        const auto& pg = sheet.pages[p];
        if (multiPage) {
            out << L"=== " << pg.name << L" ===\n\n";
        }
        if (!pg.keymap.empty()) {
            out << L"```keymap\n";
            for (const auto& kv : pg.keymap) {
                out << KeyIdToDisplayName(kv.first) << L" = " << kv.second << L"\n";
            }
            out << L"```\n\n";
        }
        bool prevWasHeader = false;
        for (size_t i = 0; i < pg.blocks.size(); ++i) {
            const auto& b = pg.blocks[i];
            if (b.kind == BlockKind::H1 && p == 0 && i == 0) continue; // already emitted top H1
            if (!b.rawLine.empty()) {
                out << b.rawLine << L"\n";
                if (b.kind == BlockKind::TableRow && b.isTableHeader) {
                    size_t nc = (std::max<size_t>)(1, b.cells.size());
                    out << L"|";
                    for (size_t c = 0; c < nc; ++c) out << L"------|";
                    out << L"\n";
                    prevWasHeader = true;
                } else {
                    prevWasHeader = false;
                }
                if (b.kind == BlockKind::H2 || b.kind == BlockKind::H3) {
                    // keep tight
                }
            }
        }
        if (p + 1 < sheet.pages.size()) out << L"\n";
    }

    std::string utf8 = WideToUtf8(out.str());
    std::ofstream fout(std::filesystem::path(sheet.path), std::ios::binary | std::ios::trunc);
    if (!fout) return false;
    fout.write(utf8.data(), (std::streamsize)utf8.size());
    fout.close();
    sheet.lastWriteTime = GetFileMTime(sheet.path);
    return true;
}

} // namespace keyveil
