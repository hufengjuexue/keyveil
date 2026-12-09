#pragma once
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include <algorithm>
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
    std::vector<std::vector<InlineSpan>> cells;
};

struct Sheet {
    std::wstring id;
    std::wstring path;
    std::wstring title;
    std::vector<std::wstring> processes;
    std::wstring position = L"bottom-right";
    int width = 480;
    std::map<std::wstring, std::wstring> keymap; // normalized key id -> action label
    std::vector<Block> blocks;
};

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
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
        {L"rbracket", L"]"}, {L"oemclosebrackets", L"]"}
    };
    auto it = kAliases.find(k);
    return (it != kAliases.end()) ? it->second : k;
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

inline Sheet ParseMarkdownFile(const std::wstring& path) {
    Sheet sheet;
    sheet.path = path;
    size_t sl = path.find_last_of(L"\\/");
    std::wstring fn = (sl == std::wstring::npos) ? path : path.substr(sl + 1);
    size_t dot = fn.find_last_of(L'.');
    sheet.id = (dot == std::wstring::npos) ? fn : fn.substr(0, dot);

    std::ifstream fin(path.c_str(), std::ios::binary);
    if (!fin) {
        sheet.title = sheet.id;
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
                    try { sheet.width = (std::max)(340, (std::min)(820, std::stoi(val))); } catch (...) {}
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

    bool inTable = false;
    bool inCodeFence = false;
    bool inKeymapFence = false;
    for (; idx < lines.size(); ++idx) {
        std::wstring t = Trim(lines[idx]);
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
            size_t eq = t.find(L'=');
            if (eq != std::wstring::npos) {
                std::wstring k = NormalizeKeyId(t.substr(0, eq));
                std::wstring v = Trim(t.substr(eq + 1));
                if (!k.empty() && !v.empty()) sheet.keymap[k] = v;
            }
            continue;
        }
        if (inCodeFence) {
            Block b;
            b.kind = BlockKind::Paragraph;
            b.cells.push_back({{InlineKind::Code, lines[idx], 0.0f}});
            sheet.blocks.push_back(b);
            continue;
        }
        if (t.empty()) {
            inTable = false;
            continue;
        }
        if (t == L"---" || t == L"***") {
            inTable = false;
            sheet.blocks.push_back({BlockKind::Divider, false, {}});
            continue;
        }
        if (t.rfind(L"# ", 0) == 0) {
            inTable = false;
            std::wstring h = Trim(t.substr(2));
            if (sheet.title.empty()) sheet.title = h;
            sheet.blocks.push_back({BlockKind::H1, false, {ParseInline(h)}});
            continue;
        }
        if (t.rfind(L"## ", 0) == 0) {
            inTable = false;
            sheet.blocks.push_back({BlockKind::H2, false, {ParseInline(Trim(t.substr(3)))}});
            continue;
        }
        if (t.rfind(L"### ", 0) == 0) {
            inTable = false;
            sheet.blocks.push_back({BlockKind::H3, false, {ParseInline(Trim(t.substr(4)))}});
            continue;
        }
        if (t.front() == L'|') {
            if (IsTableSeparator(t)) continue;
            Block b;
            b.kind = BlockKind::TableRow;
            b.isTableHeader = !inTable && (idx + 1 < lines.size() && IsTableSeparator(Trim(lines[idx + 1])));
            inTable = true;
            for (const auto& cell : SplitTableCells(t)) {
                b.cells.push_back(ParseInline(cell));
            }
            sheet.blocks.push_back(b);
            continue;
        }
        inTable = false;
        if ((t.rfind(L"- ", 0) == 0) || (t.rfind(L"* ", 0) == 0)) {
            sheet.blocks.push_back({BlockKind::ListItem, false, {ParseInline(Trim(t.substr(2)))}});
            continue;
        }
        sheet.blocks.push_back({BlockKind::Paragraph, false, {ParseInline(t)}});
    }

    if (sheet.title.empty()) sheet.title = sheet.id;
    return sheet;
}

} // namespace keyveil
