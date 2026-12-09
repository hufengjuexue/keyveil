#pragma once
#include "md_parser.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace keyveil {

enum class ViewFilter {
    All = 0,
    Diagram = 1,
    Text = 2
};

enum class HitKind {
    SheetItem = 1,
    PinFocus = 2,
    Close = 3,
    ViewFilterBtn = 4,
    KeyBind = 5,
    NewSheet = 6,
    BindProcess = 7,
    AddPage = 8,
    AddMove = 9,
    ToggleWatch = 10,
    PageTab = 11,
    TogglePeek = 12,
    ToggleUsedOnly = 13
};

struct HitRect {
    Gdiplus::RectF rect;
    HitKind kind = HitKind::SheetItem;
    int index = -1;
    std::wstring keyId;
};

struct SheetRuntimePos {
    bool hasCustomPos = false;
    int x = 0;
    int y = 0;
    BYTE alpha = 240; // 110..255 SourceConstantAlpha
};

struct RenderState {
    bool browseMode = true;
    bool unlockedMove = false;
    bool watchAuto = false;
    bool usedKeysOnly = false;
    int peekKeyMode = 0; // 0=off, 1=~ (OEM_3), 2=LAlt, 3=CapsLock
    ViewFilter viewFilter = ViewFilter::All;
    int selectedIdx = 0;
    int pageIdx = 0;
    int scrollY = 0;
    int maxScrollY = 0;
    std::vector<HitRect> hitRects;
    std::map<std::wstring, SheetRuntimePos> posPrefs;
};

inline void AddRoundRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float d = (std::min)(r * 2.0f, (std::min)(w, h));
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void DrawArrowGlyph(Gdiplus::Graphics& g, float cx, float cy, float size, float angleDeg) {
    using namespace Gdiplus;
    GraphicsState st = g.Save();
    g.TranslateTransform(cx, cy);
    g.RotateTransform(angleDeg);
    float s = size * 0.42f;
    PointF pts[7] = {
        { -s * 0.9f, -s * 0.25f }, {  s * 0.1f, -s * 0.25f }, {  s * 0.1f, -s * 0.72f },
        {  s * 0.95f, 0.0f      }, {  s * 0.1f,  s * 0.72f }, {  s * 0.1f,  s * 0.25f },
        { -s * 0.9f,  s * 0.25f }
    };
    SolidBrush br(Color(255, 255, 212, 94));
    g.FillPolygon(&br, pts, 7);
    g.Restore(st);
}

inline float MeasureStringWidth(Gdiplus::Graphics& g, const std::wstring& s, const Gdiplus::Font& font) {
    if (s.empty()) return 0.0f;
    Gdiplus::RectF layout(0, 0, 2000.0f, 200.0f);
    Gdiplus::RectF bound;
    Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    g.MeasureString(s.c_str(), (int)s.size(), &font, layout, &sf, &bound);
    return bound.Width;
}

inline float FlowSpans(
    Gdiplus::Graphics& g, const std::vector<InlineSpan>& spans,
    float startX, float startY, float maxW, float baseFontPx,
    bool isHeader, bool draw, Gdiplus::Color textColor
) {
    using namespace Gdiplus;
    FontFamily ff(L"Microsoft YaHei UI");
    FontFamily monoFf(L"Consolas");
    Font regFont(&ff, baseFontPx, isHeader ? FontStyleBold : FontStyleRegular, UnitPixel);
    Font boldFont(&ff, baseFontPx, FontStyleBold, UnitPixel);
    Font codeFont(&monoFf, baseFontPx * 0.90f, FontStyleBold, UnitPixel);
    Font badgeFont(&ff, baseFontPx * 0.78f, FontStyleBold, UnitPixel);

    StringFormat sf(StringFormat::GenericTypographic());
    sf.SetFormatFlags(StringFormatFlagsMeasureTrailingSpaces);

    const float lineH = baseFontPx * 1.62f;
    float x = startX, y = startY;
    auto newLine = [&]() { x = startX; y += lineH; };

    for (const auto& sp : spans) {
        if (sp.kind == InlineKind::Arrow) {
            float w = baseFontPx * 1.25f;
            if (x > startX && x + w > startX + maxW) newLine();
            if (draw) DrawArrowGlyph(g, x + w * 0.5f, y + lineH * 0.48f, baseFontPx * 1.15f, sp.angleDeg);
            x += w + 2.0f;
        } else if (sp.kind == InlineKind::Punch || sp.kind == InlineKind::Kick) {
            float tw = MeasureStringWidth(g, sp.text, badgeFont);
            float w = (std::max)(baseFontPx * 1.45f, tw + 11.0f);
            float h = baseFontPx * 1.32f;
            if (x > startX && x + w > startX + maxW) newLine();
            if (draw) {
                float py = y + (lineH - h) * 0.45f;
                GraphicsPath pill;
                AddRoundRect(pill, x, py, w, h, h * 0.5f);
                Color cTop = (sp.kind == InlineKind::Punch) ? Color(255, 131, 196, 255) : Color(255, 255, 187, 122);
                Color cBot = (sp.kind == InlineKind::Punch) ? Color(255, 90, 169, 255) : Color(255, 255, 145, 70);
                LinearGradientBrush lg(PointF(x, py), PointF(x, py + h), cTop, cBot);
                g.FillPath(&lg, &pill);
                SolidBrush tb(Color(255, 13, 10, 18));
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(sp.text.c_str(), (int)sp.text.size(), &badgeFont, RectF(x, py, w, h), &cf, &tb);
            }
            x += w + 3.0f;
        } else if (sp.kind == InlineKind::Code) {
            float tw = MeasureStringWidth(g, sp.text, codeFont);
            float w = tw + 11.0f;
            float h = baseFontPx * 1.32f;
            if (x > startX && x + w > startX + maxW) newLine();
            if (draw) {
                float py = y + (lineH - h) * 0.45f;
                GraphicsPath pill;
                AddRoundRect(pill, x, py, w, h, 4.5f);
                SolidBrush bg(Color(210, 44, 36, 62));
                Pen bd(Color(150, 165, 125, 235), 1.0f);
                g.FillPath(&bg, &pill);
                g.DrawPath(&bd, &pill);
                SolidBrush tb(Color(255, 248, 226, 158));
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(sp.text.c_str(), (int)sp.text.size(), &codeFont, RectF(x, py, w, h), &cf, &tb);
            }
            x += w + 4.0f;
        } else {
            const Font& f = (sp.kind == InlineKind::Bold) ? boldFont : regFont;
            Color col = (sp.kind == InlineKind::Bold) ? Color(255, 255, 255, 255) : textColor;
            std::wstring rem = sp.text;
            while (!rem.empty()) {
                float avail = (startX + maxW) - x;
                if (avail < baseFontPx * 1.2f && x > startX) { newLine(); avail = maxW; }
                size_t fit = rem.size();
                if (MeasureStringWidth(g, rem, f) > avail) {
                    size_t lo = 1, hi = rem.size();
                    while (lo < hi) {
                        size_t mid = (lo + hi + 1) / 2;
                        if (MeasureStringWidth(g, rem.substr(0, mid), f) <= avail) lo = mid;
                        else hi = mid - 1;
                    }
                    fit = (lo == 0) ? 1 : lo;
                }
                std::wstring chunk = rem.substr(0, fit);
                float cw = MeasureStringWidth(g, chunk, f);
                if (draw) {
                    SolidBrush br(col);
                    g.DrawString(chunk.c_str(), (int)chunk.size(), &f, PointF(x, y + (lineH - baseFontPx) * 0.25f), &sf, &br);
                }
                x += cw;
                rem.erase(0, fit);
                if (!rem.empty()) newLine();
            }
        }
    }
    return (y - startY) + lineH;
}

struct KeyCapDef {
    const wchar_t* id;
    const wchar_t* cap;
    float u;
};

inline bool HasAnyKey(const std::map<std::wstring, std::wstring>& km, std::initializer_list<const wchar_t*> ids) {
    for (auto* id : ids) if (km.count(id)) return true;
    return false;
}

inline float DrawGamepadDiagram(
    Gdiplus::Graphics& g,
    const std::map<std::wstring, std::wstring>& km,
    float x, float y, float w,
    bool draw, bool interactive,
    std::vector<HitRect>& hits, float scrollOffset
) {
    using namespace Gdiplus;
    const float H = 166.0f;
    if (!draw) return H;

    float padW = 196.0f, padH = 112.0f;
    float px = x + (w - padW) * 0.5f;
    float py = y + 26.0f;

    FontFamily ff(L"Microsoft YaHei UI");
    Font bFont(&ff, 9.5f, FontStyleBold, UnitPixel);
    Font lFont(&ff, 10.0f, FontStyleRegular, UnitPixel);

    // Shoulder / Trigger buttons above pad
    auto drawShoulder = [&](float bx, float by, float bw, float bh, const wchar_t* id, const wchar_t* cap) {
        bool bound = km.count(id) > 0;
        GraphicsPath p; AddRoundRect(p, bx, by, bw, bh, 5.0f);
        SolidBrush bg(bound ? Color(225, 78, 54, 120) : Color(120, 38, 30, 52));
        Pen bd(bound ? Color(235, 198, 152, 255) : Color(90, 145, 122, 184), 1.2f);
        g.FillPath(&bg, &p); g.DrawPath(&bd, &p);
        StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
        SolidBrush fg(bound ? Color(255, 255, 224, 146) : Color(140, 175, 162, 200));
        g.DrawString(cap, -1, &bFont, RectF(bx, by, bw, bh), &cf, &fg);
        if (interactive) hits.push_back({RectF(bx, by - scrollOffset, bw, bh), HitKind::KeyBind, -1, id});
    };
    drawShoulder(px + 18.0f, py - 24.0f, 34.0f, 16.0f, L"padlt", L"LT");
    drawShoulder(px + 18.0f, py - 6.0f,  42.0f, 15.0f, L"padlb", L"LB");
    drawShoulder(px + padW - 52.0f, py - 24.0f, 34.0f, 16.0f, L"padrt", L"RT");
    drawShoulder(px + padW - 60.0f, py - 6.0f,  42.0f, 15.0f, L"padrb", L"RB");

    // Controller body shell
    GraphicsPath body;
    AddRoundRect(body, px, py + 4.0f, padW, padH - 8.0f, 34.0f);
    SolidBrush bodyFill(Color(150, 34, 27, 48));
    Pen bodyBorder(Color(175, 170, 140, 224), 1.4f);
    g.FillPath(&bodyFill, &body);
    g.DrawPath(&bodyBorder, &body);

    auto drawCircleBtn = [&](float cx, float cy, float r, const wchar_t* id, const wchar_t* cap, Color accentCol) {
        bool bound = km.count(id) > 0;
        RectF rc(cx - r, cy - r, r * 2.0f, r * 2.0f);
        SolidBrush bg(bound ? accentCol : Color(130, 44, 36, 58));
        Pen bd(bound ? Color(255, 245, 240, 255) : Color(90, 150, 130, 185), 1.2f);
        g.FillEllipse(&bg, rc);
        g.DrawEllipse(&bd, rc);
        StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
        SolidBrush fg(bound ? Color(255, 16, 12, 22) : Color(150, 190, 180, 210));
        g.DrawString(cap, -1, &bFont, rc, &cf, &fg);
        if (interactive) hits.push_back({RectF(rc.X, rc.Y - scrollOffset, rc.Width, rc.Height), HitKind::KeyBind, -1, id});
    };

    // Left stick L3 + DPad
    drawCircleBtn(px + 42.0f, py + 36.0f, 14.0f, L"padl3", L"L3", Color(235, 185, 139, 255));
    drawCircleBtn(px + 68.0f, py + 68.0f, 13.0f, L"paddpad", L"十字", Color(235, 185, 139, 255));
    // Back / Start
    drawCircleBtn(px + padW * 0.5f - 16.0f, py + 36.0f, 8.5f, L"padback", L"≡", Color(235, 200, 180, 255));
    drawCircleBtn(px + padW * 0.5f + 16.0f, py + 36.0f, 8.5f, L"padstart", L"▶", Color(235, 200, 180, 255));
    // Right stick R3 + ABXY
    drawCircleBtn(px + 126.0f, py + 68.0f, 14.0f, L"padr3", L"R3", Color(235, 185, 139, 255));
    float abx = px + 156.0f, aby = py + 40.0f;
    drawCircleBtn(abx,        aby - 15.0f, 9.5f, L"pady", L"Y", Color(245, 255, 210, 90));
    drawCircleBtn(abx + 15.0f, aby,        9.5f, L"padb", L"B", Color(245, 255, 118, 118));
    drawCircleBtn(abx,        aby + 15.0f, 9.5f, L"pada", L"A", Color(245, 118, 232, 140));
    drawCircleBtn(abx - 15.0f, aby,        9.5f, L"padx", L"X", Color(245, 108, 192, 255));

    // Callout list on left and right sides of controller
    Pen linePen(Color(160, 195, 165, 240), 1.0f);
    SolidBrush txtBr(Color(245, 238, 234, 248));
    struct PadSideItem { const wchar_t* id; const wchar_t* label; bool leftSide; float yOff; float ax; float ay; };
    PadSideItem items[] = {
        {L"padlt", L"LT", true,  2.0f,  px + 18, py - 16},
        {L"padlb", L"LB", true,  22.0f, px + 18, py + 2},
        {L"padl3", L"L3", true,  44.0f, px + 28, py + 36},
        {L"paddpad", L"十字", true, 68.0f, px + 55, py + 68},
        {L"padback", L"View", true, 92.0f, px + padW * 0.5f - 16, py + 44},
        {L"padrt", L"RT", false, 2.0f,  px + padW - 18, py - 16},
        {L"padrb", L"RB", false, 22.0f, px + padW - 18, py + 2},
        {L"pady",  L"Y",  false, 42.0f, abx, aby - 15},
        {L"padb",  L"B",  false, 60.0f, abx + 15, aby},
        {L"pada",  L"A",  false, 78.0f, abx, aby + 15},
        {L"padx",  L"X",  false, 96.0f, abx - 15, aby},
        {L"padr3", L"R3", false, 114.0f, px + 126, py + 82}
    };
    for (const auto& it : items) {
        auto found = km.find(it.id);
        if (found == km.end()) continue;
        std::wstring text = std::wstring(it.label) + L" " + found->second;
        float ty = y + it.yOff;
        if (it.leftSide) {
            float tx = px - 12.0f;
            g.DrawLine(&linePen, it.ax, it.ay, tx, ty + 8.0f);
            StringFormat rf; rf.SetAlignment(StringAlignmentFar); rf.SetTrimming(StringTrimmingEllipsisCharacter); rf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(text.c_str(), (int)text.size(), &lFont, RectF(x, ty, tx - x - 4.0f, 18.0f), &rf, &txtBr);
        } else {
            float tx = px + padW + 12.0f;
            g.DrawLine(&linePen, it.ax, it.ay, tx, ty + 8.0f);
            StringFormat lf; lf.SetAlignment(StringAlignmentNear); lf.SetTrimming(StringTrimmingEllipsisCharacter); lf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(text.c_str(), (int)text.size(), &lFont, RectF(tx + 4.0f, ty, (x + w) - tx - 4.0f, 18.0f), &lf, &txtBr);
        }
    }
    return H;
}

inline float DrawKeyMouseDiagram(
    Gdiplus::Graphics& g,
    const SheetPage& page,
    float x, float y, float totalW,
    bool draw, bool interactive, bool usedKeysOnly,
    std::vector<HitRect>& hits, float scrollOffset
) {
    using namespace Gdiplus;
    const auto& km = page.keymap;
    bool hasPad = HasAnyKey(km, {L"pada",L"padb",L"padx",L"pady",L"padlb",L"padrb",L"padlt",L"padrt",L"padl3",L"padr3",L"paddpad",L"padstart",L"padback"});
    bool hasKbOrMouse = !km.empty() && (!hasPad || km.size() > 1 || interactive);
    if (km.empty() && !interactive) return 0.0f;

    bool hasRightSide = HasAnyKey(km, {L"6",L"7",L"8",L"9",L"0",L"y",L"u",L"i",L"o",L"p",L"[",L"]",L"h",L"j",L"k",L"l",L"n",L"m"});
    bool hasMouse = (!usedKeysOnly && interactive) || HasAnyKey(km, {L"mouseleft",L"mouseright",L"mousemiddle",L"mouseside1",L"mouseside2"});
    bool hasFnRow = (!usedKeysOnly && interactive) || HasAnyKey(km, {L"esc",L"f1",L"f2",L"f3",L"f4",L"f5",L"f6"});

    float mouseAreaW = hasMouse ? (std::max)(156.0f, totalW * 0.30f) : 0.0f;
    float gapKbMouse = hasMouse ? 12.0f : 0.0f;
    float kbW = totalW - mouseAreaW - gapKbMouse;

    // Build rows (in usedKeysOnly mode, only keep bound keys and non-empty rows)
    std::vector<std::vector<KeyCapDef>> allRows;
    if (hasFnRow) {
        allRows.push_back({{L"esc",L"Esc",1.0f},{L"f1",L"F1",1.0f},{L"f2",L"F2",1.0f},{L"f3",L"F3",1.0f},{L"f4",L"F4",1.0f},{L"f5",L"F5",1.0f},{L"f6",L"F6",1.0f}});
    }
    if (!hasRightSide && !usedKeysOnly) {
        allRows.push_back({{L"`",L"`",0.75f},{L"1",L"1",1.0f},{L"2",L"2",1.0f},{L"3",L"3",1.0f},{L"4",L"4",1.0f},{L"5",L"5",1.0f}});
        allRows.push_back({{L"tab",L"Tab",1.25f},{L"q",L"Q",1.0f},{L"w",L"W",1.0f},{L"e",L"E",1.0f},{L"r",L"R",1.0f},{L"t",L"T",1.0f}});
        allRows.push_back({{L"caps",L"Caps",1.55f},{L"a",L"A",1.0f},{L"s",L"S",1.0f},{L"d",L"D",1.0f},{L"f",L"F",1.0f},{L"g",L"G",1.0f}});
        allRows.push_back({{L"shift",L"Shift",1.95f},{L"z",L"Z",1.0f},{L"x",L"X",1.0f},{L"c",L"C",1.0f},{L"v",L"V",1.0f}});
        allRows.push_back({{L"ctrl",L"Ctrl",1.25f},{L"alt",L"Alt",1.25f},{L"space",L"Space",3.8f}});
    } else {
        allRows.push_back({{L"`",L"`",0.8f},{L"1",L"1",1.0f},{L"2",L"2",1.0f},{L"3",L"3",1.0f},{L"4",L"4",1.0f},{L"5",L"5",1.0f},{L"6",L"6",1.0f},{L"7",L"7",1.0f},{L"8",L"8",1.0f},{L"9",L"9",1.0f},{L"0",L"0",1.0f}});
        allRows.push_back({{L"tab",L"Tab",1.2f},{L"q",L"Q",1.0f},{L"w",L"W",1.0f},{L"e",L"E",1.0f},{L"r",L"R",1.0f},{L"t",L"T",1.0f},{L"y",L"Y",1.0f},{L"u",L"U",1.0f},{L"i",L"I",1.0f},{L"o",L"O",1.0f},{L"p",L"P",1.0f},{L"[",L"[",1.0f},{L"]",L"]",1.0f}});
        allRows.push_back({{L"caps",L"Caps",1.45f},{L"a",L"A",1.0f},{L"s",L"S",1.0f},{L"d",L"D",1.0f},{L"f",L"F",1.0f},{L"g",L"G",1.0f},{L"h",L"H",1.0f},{L"j",L"J",1.0f},{L"k",L"K",1.0f},{L"l",L"L",1.0f}});
        allRows.push_back({{L"shift",L"Shift",1.8f},{L"z",L"Z",1.0f},{L"x",L"X",1.0f},{L"c",L"C",1.0f},{L"v",L"V",1.0f},{L"b",L"B",1.0f},{L"n",L"N",1.0f},{L"m",L"M",1.0f}});
        allRows.push_back({{L"ctrl",L"Ctrl",1.2f},{L"alt",L"Alt",1.2f},{L"space",L"Space",4.4f}});
    }

    std::vector<std::vector<KeyCapDef>> visibleRows;
    int maxRowKeys = 1;
    for (const auto& r : allRows) {
        std::vector<KeyCapDef> vr;
        for (const auto& kd : r) {
            if (!usedKeysOnly || km.count(kd.id) > 0) {
                vr.push_back(usedKeysOnly ? KeyCapDef{kd.id, kd.cap, 1.0f} : kd);
            }
        }
        if (!vr.empty()) {
            maxRowKeys = (std::max)(maxRowKeys, (int)vr.size());
            visibleRows.push_back(std::move(vr));
        }
    }

    float keyGap = 4.0f;
    float unitW = 36.0f;
    float keyH = 36.0f;
    if (usedKeysOnly) {
        float fitW = (kbW - keyGap * (std::max)(0, maxRowKeys - 1)) / (float)maxRowKeys;
        unitW = (std::min)(62.0f, (std::max)(40.0f, fitW));
        keyH = 38.0f;
    } else {
        float maxUnits = hasRightSide ? 13.8f : 6.75f;
        keyGap = 3.5f;
        unitW = (kbW - keyGap * (hasRightSide ? 13.0f : 6.0f)) / maxUnits;
        keyH = (std::min)(40.0f, (std::max)(29.0f, unitW * 0.84f));
    }
    float fnH = keyH * 0.68f;

    float kbHeight = 0.0f;
    for (size_t ri = 0; ri < visibleRows.size(); ++ri) {
        bool isFn = (!usedKeysOnly && hasFnRow && ri == 0);
        kbHeight += (isFn ? fnH : keyH) + (ri + 1 < visibleRows.size() ? keyGap : 0.0f);
    }
    float mainH = hasKbOrMouse ? ((std::max)(kbHeight, hasMouse ? 188.0f : 0.0f) + 8.0f) : 0.0f;
    float padH = (hasPad || (interactive && !usedKeysOnly)) ? DrawGamepadDiagram(g, km, x, y + mainH, totalW, draw, interactive, hits, scrollOffset) : 0.0f;
    float totalH = mainH + padH;

    if (!draw || !hasKbOrMouse) return totalH;

    FontFamily ff(L"Microsoft YaHei UI");
    Font capFont(&ff, (std::max)(9.5f, keyH * 0.27f), FontStyleBold, UnitPixel);
    Font lblFont(&ff, (std::max)(9.0f, keyH * 0.26f), FontStyleRegular, UnitPixel);
    Font fnLblFont(&ff, (std::max)(8.5f, fnH * 0.36f), FontStyleBold, UnitPixel);
    Font mDescFont(&ff, 10.0f, FontStyleRegular, UnitPixel);

    auto drawKey = [&](float kx, float ky, float kw, float kh, const wchar_t* id, const wchar_t* cap, bool isFn) {
        auto it = km.find(id);
        bool bound = (it != km.end());
        GraphicsPath kp;
        AddRoundRect(kp, kx, ky, kw, kh, 5.5f);

        if (bound) {
            LinearGradientBrush bg(PointF(kx, ky), PointF(kx, ky + kh), Color(235, 68, 48, 104), Color(235, 44, 30, 72));
            Pen bd(Color(235, 198, 152, 255), 1.35f);
            g.FillPath(&bg, &kp); g.DrawPath(&bd, &kp);
            SolidBrush cb(Color(255, 255, 224, 146));
            SolidBrush lb(Color(255, 244, 240, 255));
            if (isFn) {
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                cf.SetTrimming(StringTrimmingEllipsisCharacter); cf.SetFormatFlags(StringFormatFlagsNoWrap);
                std::wstring txt = std::wstring(cap) + L" " + it->second;
                g.DrawString(txt.c_str(), (int)txt.size(), &fnLblFont, RectF(kx + 2, ky, kw - 4, kh), &cf, &lb);
            } else {
                g.DrawString(cap, -1, &capFont, PointF(kx + 4.5f, ky + 2.5f), &cb);
                StringFormat lf; lf.SetAlignment(StringAlignmentCenter); lf.SetLineAlignment(StringAlignmentFar);
                lf.SetTrimming(StringTrimmingEllipsisCharacter);
                RectF lr(kx + 2.0f, ky + kh * 0.34f, kw - 4.0f, kh * 0.62f);
                g.DrawString(it->second.c_str(), (int)it->second.size(), &lblFont, lr, &lf, &lb);
            }
        } else {
            SolidBrush bg(Color(115, 34, 27, 46));
            Pen bd(Color(75, 145, 122, 184), 1.0f);
            g.FillPath(&bg, &kp); g.DrawPath(&bd, &kp);
            SolidBrush cb(Color(125, 175, 162, 200));
            if (isFn) {
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(cap, -1, &fnLblFont, RectF(kx, ky, kw, kh), &cf, &cb);
            } else {
                g.DrawString(cap, -1, &capFont, PointF(kx + 4.5f, ky + 2.5f), &cb);
            }
        }
        if (interactive) hits.push_back({RectF(kx, ky - scrollOffset, kw, kh), HitKind::KeyBind, -1, id});
    };

    float cy = y;
    for (size_t ri = 0; ri < visibleRows.size(); ++ri) {
        bool isFn = (!usedKeysOnly && hasFnRow && ri == 0);
        float rh = isFn ? fnH : keyH;
        float cx = x;
        for (size_t ci = 0; ci < visibleRows[ri].size(); ++ci) {
            const auto& kd = visibleRows[ri][ci];
            float kw = kd.u * unitW + (isFn && ci > 0 ? 6.0f : 0.0f);
            if (isFn && ci == 1) cx += unitW * 0.35f;
            drawKey(cx, cy, kw, rh, kd.id, kd.cap, isFn);
            cx += kw + keyGap;
        }
        cy += rh + keyGap;
    }

    if (hasMouse) {
        float mx = x + kbW + gapKbMouse;
        float mw = 72.0f, mh = 112.0f;
        float bodyX = mx + (mouseAreaW - mw) * 0.5f + 14.0f;
        if (bodyX + mw > x + totalW - 4.0f) bodyX = x + totalW - mw - 6.0f;
        float bodyY = y + 26.0f;

        GraphicsPath mBody; AddRoundRect(mBody, bodyX, bodyY, mw, mh, 30.0f);
        SolidBrush mFill(Color(150, 32, 25, 44));
        Pen mBorder(Color(170, 170, 140, 224), 1.4f);
        g.FillPath(&mFill, &mBody);

        bool lBound = km.count(L"mouseleft") > 0, rBound = km.count(L"mouseright") > 0;
        bool mBound = km.count(L"mousemiddle") > 0, s2Bound = km.count(L"mouseside2") > 0, s1Bound = km.count(L"mouseside1") > 0;

        g.SetClip(&mBody);
        if (lBound) { SolidBrush lb(Color(175, 118, 78, 185)); g.FillRectangle(&lb, bodyX, bodyY, mw * 0.5f, mh * 0.44f); }
        if (rBound) { SolidBrush rb(Color(175, 92, 132, 210)); g.FillRectangle(&rb, bodyX + mw * 0.5f, bodyY, mw * 0.5f, mh * 0.44f); }
        Pen splitPen(Color(135, 185, 139, 255), 1.1f);
        g.DrawLine(&splitPen, bodyX + mw * 0.5f, bodyY, bodyX + mw * 0.5f, bodyY + mh * 0.44f);
        g.DrawLine(&splitPen, bodyX, bodyY + mh * 0.44f, bodyX + mw, bodyY + mh * 0.44f);
        g.ResetClip();
        g.DrawPath(&mBorder, &mBody);

        GraphicsPath whPath; AddRoundRect(whPath, bodyX + mw * 0.5f - 5.5f, bodyY + 13.0f, 11.0f, 22.0f, 5.0f);
        SolidBrush whBg(mBound ? Color(245, 255, 206, 102) : Color(190, 56, 46, 76));
        g.FillPath(&whBg, &whPath); g.DrawPath(&mBorder, &whPath);

        GraphicsPath s2Path, s1Path;
        AddRoundRect(s2Path, bodyX - 4.5f, bodyY + 42.0f, 6.5f, 17.0f, 3.0f);
        AddRoundRect(s1Path, bodyX - 4.5f, bodyY + 63.0f, 6.5f, 17.0f, 3.0f);
        SolidBrush s2Bg(s2Bound ? Color(245, 185, 139, 255) : Color(170, 56, 46, 76));
        SolidBrush s1Bg(s1Bound ? Color(245, 185, 139, 255) : Color(170, 56, 46, 76));
        g.FillPath(&s2Bg, &s2Path); g.FillPath(&s1Bg, &s1Path);

        if (interactive) {
            hits.push_back({RectF(bodyX, bodyY - scrollOffset, mw * 0.5f, mh * 0.44f), HitKind::KeyBind, -1, L"mouseleft"});
            hits.push_back({RectF(bodyX + mw * 0.5f, bodyY - scrollOffset, mw * 0.5f, mh * 0.44f), HitKind::KeyBind, -1, L"mouseright"});
            hits.push_back({RectF(bodyX + mw * 0.5f - 7.0f, bodyY + 11.0f - scrollOffset, 14.0f, 26.0f), HitKind::KeyBind, -1, L"mousemiddle"});
            hits.push_back({RectF(bodyX - 8.0f, bodyY + 40.0f - scrollOffset, 12.0f, 20.0f), HitKind::KeyBind, -1, L"mouseside2"});
            hits.push_back({RectF(bodyX - 8.0f, bodyY + 62.0f - scrollOffset, 12.0f, 20.0f), HitKind::KeyBind, -1, L"mouseside1"});
        }

        Pen callPen(Color(180, 210, 175, 255), 1.1f);
        SolidBrush callTitle(Color(255, 255, 222, 142)), callText(Color(245, 236, 234, 248));
        auto drawCallout = [&](float px, float py2, float tx, float ty, const std::wstring& title, const std::wstring& desc) {
            g.DrawLine(&callPen, px, py2, tx, ty);
            SolidBrush dot(Color(255, 255, 222, 142)); g.FillEllipse(&dot, px - 2.5f, py2 - 2.5f, 5.0f, 5.0f);
            StringFormat sf; sf.SetAlignment(StringAlignmentFar); sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
            std::wstring full = title + L" " + desc;
            g.DrawString(full.c_str(), (int)full.size(), &mDescFont, RectF(mx - 4.0f, ty - 8.0f, (tx - mx) + 2.0f, 18.0f), &sf, &callText);
        };
        if (lBound) drawCallout(bodyX + 16.0f, bodyY + 12.0f, bodyX - 4.0f, bodyY - 12.0f, L"左键", km.at(L"mouseleft"));
        if (rBound) {
            float ly = bodyY - 12.0f;
            g.DrawLine(&callPen, bodyX + mw - 16.0f, bodyY + 12.0f, bodyX + mw - 4.0f, ly);
            SolidBrush dot(Color(255, 130, 196, 255)); g.FillEllipse(&dot, bodyX + mw - 18.5f, bodyY + 9.5f, 5.0f, 5.0f);
            std::wstring txt = L"右键 " + km.at(L"mouseright");
            StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(txt.c_str(), (int)txt.size(), &mDescFont, RectF(bodyX + mw * 0.52f, ly - 8.0f, (x + totalW - (bodyX + mw * 0.52f)), 18.0f), &sf, &callText);
        }
        if (s2Bound) drawCallout(bodyX - 4.0f, bodyY + 50.0f, bodyX - 14.0f, bodyY + 46.0f, L"侧前", km.at(L"mouseside2"));
        if (s1Bound) drawCallout(bodyX - 4.0f, bodyY + 71.0f, bodyX - 14.0f, bodyY + 74.0f, L"侧后", km.at(L"mouseside1"));
        if (mBound) {
            float by = bodyY + mh + 14.0f;
            g.DrawLine(&callPen, bodyX + mw * 0.5f, bodyY + 35.0f, bodyX + mw * 0.5f, by - 4.0f);
            std::wstring txt = L"中键: " + km.at(L"mousemiddle");
            StringFormat cf; cf.SetAlignment(StringAlignmentCenter);
            g.DrawString(txt.c_str(), (int)txt.size(), &mDescFont, RectF(mx, by - 3.0f, mouseAreaW, 18.0f), &cf, &callTitle);
        }
    }
    return totalH;
}

inline float MeasureAndDrawPage(
    Gdiplus::Graphics& g, const Sheet& sheet, int pageIdx,
    float x, float y, float w, float basePx,
    bool draw, bool compact, bool interactive, bool usedKeysOnly,
    ViewFilter filter, std::vector<HitRect>& hits, float scrollOffset
) {
    using namespace Gdiplus;
    if (sheet.pages.empty()) return 0.0f;
    const SheetPage& page = sheet.pages[(std::max)(0, (std::min)(pageIdx, (int)sheet.pages.size() - 1))];

    float curY = y;
    Color ink(240, 234, 228, 244), muted(220, 184, 174, 200), accent(255, 185, 139, 255);
    Pen divPen(Color(70, 185, 139, 255), 1.0f), rowPen(Color(38, 255, 255, 255), 1.0f);

    if (filter != ViewFilter::Text && (!page.keymap.empty() || interactive)) {
        float dh = DrawKeyMouseDiagram(g, page, x, curY, w, draw, interactive, usedKeysOnly, hits, scrollOffset);
        curY += dh + 6.0f;
        if (filter == ViewFilter::Diagram && !page.keymap.empty()) return curY - y;
    }

    for (size_t i = 0; i < page.blocks.size(); ++i) {
        const auto& b = page.blocks[i];
        if (b.kind == BlockKind::H1) {
            if (compact || !page.keymap.empty() || interactive) continue;
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 1.38f, true, draw, Color(255, 245, 240, 255));
            curY += h + 8.0f;
        } else if (b.kind == BlockKind::H2) {
            curY += (compact ? 5.0f : 10.0f);
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 1.0f, true, draw, accent);
            if (draw) g.DrawLine(&divPen, x, curY + h + 1.0f, x + w, curY + h + 1.0f);
            curY += h + (compact ? 4.0f : 7.0f);
        } else if (b.kind == BlockKind::H3) {
            curY += 4.0f;
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 0.94f, true, draw, muted);
            curY += h + 3.0f;
        } else if (b.kind == BlockKind::Divider) {
            curY += 5.0f; if (draw) g.DrawLine(&rowPen, x, curY, x + w, curY); curY += 6.0f;
        } else if (b.kind == BlockKind::ListItem) {
            if (draw) { SolidBrush dotBr(accent); g.FillEllipse(&dotBr, x + 3.0f, curY + basePx * 0.62f, 4.5f, 4.5f); }
            float h = FlowSpans(g, b.cells[0], x + 14.0f, curY, w - 14.0f, basePx, false, draw, ink);
            if (draw) g.DrawLine(&rowPen, x, curY + h + 2.0f, x + w, curY + h + 2.0f);
            curY += h + (compact ? 4.0f : 6.0f);
        } else if (b.kind == BlockKind::TableRow) {
            size_t nc = (std::max<size_t>)(1, b.cells.size());
            float col0W = (nc == 2) ? w * 0.42f : w / (float)nc;
            float maxRowH = 0.0f, cx = x;
            for (size_t c = 0; c < nc; ++c) {
                float cw = (nc == 2) ? (c == 0 ? col0W - 8.0f : (w - col0W)) : (w / (float)nc - 6.0f);
                Color tc = b.isTableHeader ? accent : ink;
                float ch = FlowSpans(g, b.cells[c], cx, curY, cw, b.isTableHeader ? basePx * 0.88f : basePx, b.isTableHeader, draw, tc);
                maxRowH = (std::max)(maxRowH, ch);
                cx += (nc == 2 && c == 0) ? col0W : (w / (float)nc);
            }
            if (draw) { Pen& p = b.isTableHeader ? divPen : rowPen; g.DrawLine(&p, x, curY + maxRowH + 2.0f, x + w, curY + maxRowH + 2.0f); }
            curY += maxRowH + (compact ? 4.0f : 6.0f);
        } else {
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx, false, draw, muted);
            curY += h + (compact ? 3.0f : 5.0f);
        }
    }
    return curY - y;
}

inline void ComputeWindowSize(const std::vector<Sheet>& sheets, RenderState& st, int& outW, int& outH) {
    if (st.browseMode) {
        outW = 1040;
        outH = 680;
        return;
    }
    if (sheets.empty() || st.selectedIdx < 0 || st.selectedIdx >= (int)sheets.size()) {
        outW = 360; outH = 120; return;
    }
    const Sheet& sh = sheets[st.selectedIdx];
    int pIdx = (std::max)(0, (std::min)(st.pageIdx, (int)sh.pages.size() - 1));
    const auto& km = sh.pages.empty() ? std::map<std::wstring, std::wstring>{} : sh.pages[pIdx].keymap;
    bool hasRight = HasAnyKey(km, {L"6",L"7",L"8",L"9",L"0",L"y",L"u",L"i",L"o",L"p",L"[",L"]",L"h",L"j",L"k",L"l",L"n",L"m"});
    bool hasMouse = HasAnyKey(km, {L"mouseleft",L"mouseright",L"mousemiddle",L"mouseside1",L"mouseside2"});
    if (st.usedKeysOnly && !km.empty()) {
        int kbCount = 0;
        for (const auto& kv : km) {
            if (kv.first.rfind(L"mouse", 0) != 0 && kv.first.rfind(L"pad", 0) != 0) ++kbCount;
        }
        int cols = (std::min)(7, (std::max)(2, (kbCount + 2) / 3));
        int estW = 36 + cols * 52 + (hasMouse ? 176 : 0);
        outW = (std::min)(sh.width, (std::max)(310, estW));
    } else {
        int minW = km.empty() ? 380 : (hasRight ? 640 : 480);
        outW = km.empty() ? (std::min)(sh.width, 440) : (std::max)(sh.width, minW);
    }

    HDC hdc = GetDC(nullptr), mem = CreateCompatibleDC(hdc);
    BITMAPINFO bmi{}; bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bmi.bmiHeader.biWidth = 1; bmi.bmiHeader.biHeight = -1;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, hbm);
    {
        Gdiplus::Graphics g(mem);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        std::vector<HitRect> dummy;
        float contentH = MeasureAndDrawPage(g, sh, pIdx, 14.0f, 38.0f, (float)(outW - 28), 11.5f, false, true, false, st.usedKeysOnly, st.viewFilter, dummy, 0.0f);
        int maxH = (int)(GetSystemMetrics(SM_CYSCREEN) * 0.80f);
        outH = (std::min)(maxH, (std::max)(120, (int)std::ceil(contentH + 46.0f)));
    }
    SelectObject(mem, old); DeleteObject(hbm); DeleteDC(mem); ReleaseDC(nullptr, hdc);
}

inline void RenderWindow(HWND hwnd, const std::vector<Sheet>& sheets, RenderState& st) {
    using namespace Gdiplus;
    int W = 0, H = 0;
    ComputeWindowSize(sheets, st, W, H);
    st.hitRects.clear();

    HDC hdcScreen = GetDC(nullptr), hdcMem = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi{}; bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bmi.bmiHeader.biWidth = W; bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr; HBITMAP hbm = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBm = SelectObject(hdcMem, hbm);

    {
        Graphics g(hdcMem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(Color(0, 0, 0, 0));

        GraphicsPath bgPath; AddRoundRect(bgPath, 1.5f, 1.5f, W - 3.0f, H - 3.0f, 12.0f);
        SolidBrush bgBrush(st.browseMode ? Color(244, 24, 19, 32) : Color(215, 20, 16, 28));
        g.FillPath(&bgBrush, &bgPath);

        Color borderCol = (!st.browseMode && st.unlockedMove) ? Color(240, 102, 232, 255) : Color(155, 185, 139, 255);
        Pen borderPen(borderCol, (!st.browseMode && st.unlockedMove) ? 2.2f : 1.4f);
        if (!st.browseMode && st.unlockedMove) borderPen.SetDashStyle(DashStyleDash);
        g.DrawPath(&borderPen, &bgPath);

        FontFamily ff(L"Microsoft YaHei UI");
        Font titleFont(&ff, 13.0f, FontStyleBold, UnitPixel);
        Font subFont(&ff, 10.5f, FontStyleRegular, UnitPixel);
        Font itemFont(&ff, 12.2f, FontStyleRegular, UnitPixel);
        Font itemBold(&ff, 12.2f, FontStyleBold, UnitPixel);

        auto drawBtn = [&](RectF r, const wchar_t* text, HitKind kind, int idx, bool active, bool accentStyle) {
            GraphicsPath p; AddRoundRect(p, r.X, r.Y, r.Width, r.Height, 6.0f);
            Color bg = active ? Color(165, 185, 139, 255) : (accentStyle ? Color(78, 185, 139, 255) : Color(115, 52, 42, 68));
            SolidBrush b(bg); g.FillPath(&b, &p);
            if (accentStyle && !active) { Pen pen(Color(150, 185, 139, 255), 1.0f); g.DrawPath(&pen, &p); }
            StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
            SolidBrush fg(active ? Color(255, 18, 12, 26) : Color(240, 234, 228, 246));
            g.DrawString(text, -1, &subFont, r, &cf, &fg);
            st.hitRects.push_back({r, kind, idx, L""});
        };

        if (st.browseMode) {
            const float sideW = 212.0f;
            GraphicsPath sidePath; AddRoundRect(sidePath, 8.0f, 8.0f, sideW - 12.0f, H - 16.0f, 9.0f);
            SolidBrush sideBg(Color(232, 34, 26, 43)); g.FillPath(&sideBg, &sidePath);

            SolidBrush logoBr(Color(255, 185, 139, 255));
            g.DrawString(L"KEYVEIL · 键位魔导书", -1, &titleFont, PointF(18.0f, 16.0f), &logoBr);
            drawBtn(RectF(16.0f, 40.0f, sideW - 28.0f, 26.0f), L"+ 新建游戏卡片", HitKind::NewSheet, 0, false, true);

            float iy = 76.0f;
            for (int idx = 0; idx < (int)sheets.size() && iy + 40.0f < H - 44.0f; ++idx) {
                RectF r(14.0f, iy, sideW - 24.0f, 38.0f);
                bool active = (idx == st.selectedIdx);
                if (active) {
                    GraphicsPath ap; AddRoundRect(ap, r.X, r.Y, r.Width, r.Height, 6.0f);
                    SolidBrush abFill(Color(65, 185, 139, 255)); g.FillPath(&abFill, &ap);
                    Pen apPen(Color(145, 185, 139, 255), 1.0f); g.DrawPath(&apPen, &ap);
                }
                SolidBrush tb(active ? Color(255, 255, 255, 255) : Color(220, 215, 206, 228));
                StringFormat sf; sf.SetTrimming(StringTrimmingEllipsisCharacter); sf.SetFormatFlags(StringFormatFlagsNoWrap);
                bool hasProc = !sheets[idx].processes.empty();
                g.DrawString(sheets[idx].title.c_str(), -1, active ? &itemBold : &itemFont,
                    RectF(r.X + 10.0f, r.Y + (hasProc ? 3.0f : 9.0f), r.Width - 16.0f, 20.0f), &sf, &tb);
                if (hasProc) {
                    SolidBrush pb(Color(180, 165, 215, 255));
                    g.DrawString(sheets[idx].processes[0].c_str(), -1, &subFont, RectF(r.X + 10.0f, r.Y + 21.0f, r.Width - 16.0f, 15.0f), &sf, &pb);
                }
                st.hitRects.push_back({r, HitKind::SheetItem, idx, L""});
                iy += 42.0f;
            }
            SolidBrush footBr(Color(160, 179, 167, 192));
            g.DrawString(L"点击键帽/鼠标/手柄可直接录字", -1, &subFont, PointF(16.0f, H - 30.0f), &footBr);

            // Top Action Bar
            float bx = sideW + 14.0f;
            drawBtn(RectF(bx, 14.0f, 68.0f, 26.0f), L"绑定进程", HitKind::BindProcess, 0, false, false); bx += 73.0f;
            drawBtn(RectF(bx, 14.0f, 56.0f, 26.0f), L"+ 场景", HitKind::AddPage, 0, false, false); bx += 61.0f;
            drawBtn(RectF(bx, 14.0f, 56.0f, 26.0f), L"+ 招式", HitKind::AddMove, 0, false, false); bx += 61.0f;
            drawBtn(RectF(bx, 14.0f, 84.0f, 26.0f), st.watchAuto ? L"自动切游:开" : L"自动切游:关", HitKind::ToggleWatch, 0, st.watchAuto, false); bx += 89.0f;
            drawBtn(RectF(bx, 14.0f, 78.0f, 26.0f), st.usedKeysOnly ? L"只显已绑:开" : L"只显已绑:关", HitKind::ToggleUsedOnly, 0, st.usedKeysOnly, false); bx += 83.0f;
            const wchar_t* peekLbl = (st.peekKeyMode == 1) ? L"偷看:按住~" : (st.peekKeyMode == 2 ? L"偷看:按住Alt" : (st.peekKeyMode == 3 ? L"偷看:按Caps" : L"偷看模式:关"));
            drawBtn(RectF(bx, 14.0f, 84.0f, 26.0f), peekLbl, HitKind::TogglePeek, 0, st.peekKeyMode != 0, false);

            drawBtn(RectF(W - 172.0f, 14.0f, 96.0f, 26.0f), L"钉在游戏角落", HitKind::PinFocus, 0, false, true);
            drawBtn(RectF(W - 68.0f, 14.0f, 52.0f, 26.0f), L"收起", HitKind::Close, 0, false, false);

            // Second bar: Page tabs (left) + View filter (right)
            float tx = sideW + 14.0f;
            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                const auto& sh = sheets[st.selectedIdx];
                for (int pi = 0; pi < (int)sh.pages.size(); ++pi) {
                    float pw = (std::max)(56.0f, MeasureStringWidth(g, sh.pages[pi].name, subFont) + 20.0f);
                    drawBtn(RectF(tx, 46.0f, pw, 22.0f), sh.pages[pi].name.c_str(), HitKind::PageTab, pi, pi == st.pageIdx, false);
                    tx += pw + 6.0f;
                }
            }
            struct TabDef { const wchar_t* label; int id; float w; };
            TabDef vtabs[3] = { {L"全部", 0, 48.0f}, {L"透视图", 1, 56.0f}, {L"出招表", 2, 56.0f} };
            float vx = W - 186.0f;
            for (const auto& vt : vtabs) {
                drawBtn(RectF(vx, 46.0f, vt.w, 22.0f), vt.label, HitKind::ViewFilterBtn, vt.id, (int)st.viewFilter == vt.id, false);
                vx += vt.w + 5.0f;
            }

            // Content area
            float contentX = sideW + 14.0f, contentY = 76.0f;
            float contentW = W - contentX - 20.0f, contentH = H - contentY - 14.0f;
            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                const auto& sh = sheets[st.selectedIdx];
                std::vector<HitRect> dummy;
                float totalH = MeasureAndDrawPage(g, sh, st.pageIdx, contentX, contentY, contentW, 13.0f, false, false, !st.usedKeysOnly, st.usedKeysOnly, st.viewFilter, dummy, 0.0f);
                st.maxScrollY = (std::max)(0, (int)std::ceil(totalH - contentH));
                st.scrollY = (std::max)(0, (std::min)(st.scrollY, st.maxScrollY));

                g.SetClip(RectF(contentX - 4.0f, contentY, contentW + 10.0f, contentH));
                std::vector<HitRect> bodyHits;
                MeasureAndDrawPage(g, sh, st.pageIdx, contentX, contentY - (float)st.scrollY, contentW, 13.0f, true, false, !st.usedKeysOnly, st.usedKeysOnly, st.viewFilter, bodyHits, 0.0f);
                for (const auto& bh : bodyHits) {
                    if (bh.rect.Y + bh.rect.Height > contentY && bh.rect.Y < contentY + contentH) {
                        st.hitRects.push_back(bh);
                    }
                }
                g.ResetClip();

                if (st.maxScrollY > 0) {
                    float barH = (std::max)(24.0f, contentH * (contentH / (contentH + st.maxScrollY)));
                    float barY = contentY + (contentH - barH) * ((float)st.scrollY / (float)st.maxScrollY);
                    SolidBrush sb(Color(130, 185, 139, 255));
                    GraphicsPath sp; AddRoundRect(sp, W - 12.0f, barY, 4.0f, barH, 2.0f);
                    g.FillPath(&sb, &sp);
                }
            }
        } else {
            std::wstring title = (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size())
                ? sheets[st.selectedIdx].title : L"Keyveil";
            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size() && sheets[st.selectedIdx].pages.size() > 1) {
                int pi = (std::max)(0, (std::min)(st.pageIdx, (int)sheets[st.selectedIdx].pages.size() - 1));
                title += L" · [" + sheets[st.selectedIdx].pages[pi].name + L"]";
            }
            SolidBrush tb(Color(245, 240, 234, 255));
            g.DrawString(title.c_str(), -1, &titleFont, PointF(14.0f, 10.0f), &tb);

            StringFormat rf; rf.SetAlignment(StringAlignmentFar);
            SolidBrush hb(st.unlockedMove ? Color(255, 102, 232, 255) : Color(170, 185, 172, 204));
            std::wstring hintTxt = L"F8摆位 · F9隐显 · F10切页 · Alt+/编辑";
            if (st.unlockedMove && !sheets.empty() && st.selectedIdx < (int)sheets.size()) {
                BYTE curA = 240;
                auto pit = st.posPrefs.find(sheets[st.selectedIdx].id);
                if (pit != st.posPrefs.end()) curA = pit->second.alpha;
                int pct = (int)(curA * 100 / 255);
                hintTxt = L"拖动摆位 · 滚轮透明度 " + std::to_wstring(pct) + L"% · F8锁回穿透";
            }
            g.DrawString(hintTxt.c_str(), -1, &subFont, PointF(W - 12.0f, 12.0f), &rf, &hb);

            Pen topDiv(Color(75, 185, 139, 255), 1.0f);
            g.DrawLine(&topDiv, 12.0f, 32.0f, W - 12.0f, 32.0f);

            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                g.SetClip(RectF(8.0f, 36.0f, W - 16.0f, H - 44.0f));
                std::vector<HitRect> dummy;
                MeasureAndDrawPage(g, sheets[st.selectedIdx], st.pageIdx, 14.0f, 38.0f, (float)(W - 28), 11.5f, true, true, false, st.usedKeysOnly, st.viewFilter, dummy, 0.0f);
                g.ResetClip();
            }
        }
    }

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    POINT ptDst{ (sw - W) / 2, (sh - H) / 2 };
    BYTE globalAlpha = 255;
    if (!st.browseMode && !sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
        const auto& curSheet = sheets[st.selectedIdx];
        auto pit = st.posPrefs.find(curSheet.id);
        if (pit != st.posPrefs.end()) {
            globalAlpha = pit->second.alpha;
            if (pit->second.hasCustomPos) {
                ptDst = { (std::max)(0, (std::min)(sw - W, pit->second.x)), (std::max)(0, (std::min)(sh - H, pit->second.y)) };
            } else {
                const std::wstring& pos = curSheet.position;
                if (pos == L"top-right") ptDst = { sw - W - 18, 18 };
                else if (pos == L"bottom-left") ptDst = { 18, sh - H - 18 };
                else if (pos == L"top-left") ptDst = { 18, 18 };
                else if (pos == L"center") ptDst = { (sw - W) / 2, (sh - H) / 2 };
                else ptDst = { sw - W - 18, sh - H - 18 };
            }
        } else {
            const std::wstring& pos = curSheet.position;
            if (pos == L"top-right") ptDst = { sw - W - 18, 18 };
            else if (pos == L"bottom-left") ptDst = { 18, sh - H - 18 };
            else if (pos == L"top-left") ptDst = { 18, 18 };
            else if (pos == L"center") ptDst = { (sw - W) / 2, (sh - H) / 2 };
            else ptDst = { sw - W - 18, sh - H - 18 };
        }
    }

    POINT ptSrc{ 0, 0 }; SIZE sz{ W, H };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, globalAlpha, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, hdcScreen, &ptDst, &sz, hdcMem, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(hdcMem, oldBm); DeleteObject(hbm); DeleteDC(hdcMem); ReleaseDC(nullptr, hdcScreen);
}

} // namespace keyveil
