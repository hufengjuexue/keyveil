#pragma once
#include "md_parser.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace keyveil {

enum class ViewFilter {
    All = 0,     // Diagram + Cheatsheet
    Diagram = 1, // Keyboard & Mouse schematic only
    Text = 2     // Markdown / combos only
};

struct HitRect {
    Gdiplus::RectF rect;
    int kind = 0; // 1=sheet, 2=pin/focus, 3=close, 4=viewFilter(index=0/1/2)
    int index = -1;
};

struct RenderState {
    bool browseMode = true;
    ViewFilter viewFilter = ViewFilter::All;
    int selectedIdx = 0;
    int scrollY = 0;
    int maxScrollY = 0;
    std::vector<HitRect> hitRects;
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
        { -s * 0.9f, -s * 0.25f },
        {  s * 0.1f, -s * 0.25f },
        {  s * 0.1f, -s * 0.72f },
        {  s * 0.95f, 0.0f      },
        {  s * 0.1f,  s * 0.72f },
        {  s * 0.1f,  s * 0.25f },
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
    Gdiplus::Graphics& g,
    const std::vector<InlineSpan>& spans,
    float startX, float startY, float maxW,
    float baseFontPx, bool isHeader, bool draw,
    Gdiplus::Color textColor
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
    float x = startX;
    float y = startY;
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
                if (avail < baseFontPx * 1.2f && x > startX) {
                    newLine();
                    avail = maxW;
                }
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

// Keyboard + Mouse schematic blueprint renderer. Returns height used.
inline float DrawKeyMouseDiagram(
    Gdiplus::Graphics& g,
    const Sheet& sheet,
    float x, float y, float totalW,
    bool draw
) {
    using namespace Gdiplus;
    if (sheet.keymap.empty()) return 0.0f;

    const auto& km = sheet.keymap;
    bool hasRightSide = HasAnyKey(km, {L"6",L"7",L"8",L"9",L"0",L"y",L"u",L"i",L"o",L"p",L"[",L"]",L"h",L"j",L"k",L"l",L"n",L"m"});
    bool hasMouse = HasAnyKey(km, {L"mouseleft",L"mouseright",L"mousemiddle",L"mouseside1",L"mouseside2"});
    bool hasFnRow = HasAnyKey(km, {L"esc",L"f1",L"f2",L"f3",L"f4",L"f5",L"f6"});

    float mouseAreaW = hasMouse ? (std::max)(156.0f, totalW * 0.31f) : 0.0f;
    float gapKbMouse = hasMouse ? 12.0f : 0.0f;
    float kbW = totalW - mouseAreaW - gapKbMouse;

    float maxUnits = hasRightSide ? 13.8f : 6.75f;
    float keyGap = 3.5f;
    float unitW = (kbW - keyGap * (hasRightSide ? 13.0f : 6.0f)) / maxUnits;
    float keyH = (std::min)(40.0f, (std::max)(30.0f, unitW * 0.84f));
    float fnH = keyH * 0.66f;

    float kbHeight = (hasFnRow ? fnH + keyGap : 0.0f) + 5.0f * keyH + 4.0f * keyGap;
    float totalH = (std::max)(kbHeight, hasMouse ? 204.0f : 0.0f) + 8.0f;

    if (!draw) return totalH;

    FontFamily ff(L"Microsoft YaHei UI");
    Font capFont(&ff, (std::max)(9.0f, keyH * 0.27f), FontStyleBold, UnitPixel);
    Font lblFont(&ff, (std::max)(8.5f, keyH * 0.25f), FontStyleRegular, UnitPixel);
    Font fnLblFont(&ff, (std::max)(8.0f, fnH * 0.36f), FontStyleBold, UnitPixel);
    Font mTitleFont(&ff, 10.5f, FontStyleBold, UnitPixel);
    Font mDescFont(&ff, 10.0f, FontStyleRegular, UnitPixel);

    auto drawKey = [&](float kx, float ky, float kw, float kh, const wchar_t* id, const wchar_t* cap, bool isFn) {
        auto it = km.find(id);
        bool bound = (it != km.end());
        GraphicsPath kp;
        AddRoundRect(kp, kx, ky, kw, kh, 5.5f);

        if (bound) {
            LinearGradientBrush bg(PointF(kx, ky), PointF(kx, ky + kh), Color(235, 68, 48, 104), Color(235, 44, 30, 72));
            Pen bd(Color(235, 198, 152, 255), 1.35f);
            g.FillPath(&bg, &kp);
            g.DrawPath(&bd, &kp);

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
            g.FillPath(&bg, &kp);
            g.DrawPath(&bd, &kp);
            SolidBrush cb(Color(125, 175, 162, 200));
            if (isFn) {
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(cap, -1, &fnLblFont, RectF(kx, ky, kw, kh), &cf, &cb);
            } else {
                g.DrawString(cap, -1, &capFont, PointF(kx + 4.5f, ky + 2.5f), &cb);
            }
        }
    };

    float cy = y;
    if (hasFnRow) {
        std::vector<KeyCapDef> fnRow = {
            {L"esc", L"Esc", 1.0f}, {L"f1", L"F1", 1.0f}, {L"f2", L"F2", 1.0f},
            {L"f3", L"F3", 1.0f}, {L"f4", L"F4", 1.0f}
        };
        if (hasRightSide) {
            fnRow.push_back({L"f5", L"F5", 1.0f});
            fnRow.push_back({L"f6", L"F6", 1.0f});
        }
        float cx = x;
        for (size_t i = 0; i < fnRow.size(); ++i) {
            float kw = fnRow[i].u * unitW + (i == 0 ? 0.0f : 8.0f);
            if (i == 1) cx += unitW * 0.35f;
            drawKey(cx, cy, kw, fnH, fnRow[i].id, fnRow[i].cap, true);
            cx += kw + keyGap;
        }
        cy += fnH + keyGap;
    }

    std::vector<std::vector<KeyCapDef>> rows;
    if (!hasRightSide) {
        rows = {
            {{L"`",L"`",0.75f}, {L"1",L"1",1.0f}, {L"2",L"2",1.0f}, {L"3",L"3",1.0f}, {L"4",L"4",1.0f}, {L"5",L"5",1.0f}},
            {{L"tab",L"Tab",1.25f}, {L"q",L"Q",1.0f}, {L"w",L"W",1.0f}, {L"e",L"E",1.0f}, {L"r",L"R",1.0f}, {L"t",L"T",1.0f}},
            {{L"caps",L"Caps",1.55f}, {L"a",L"A",1.0f}, {L"s",L"S",1.0f}, {L"d",L"D",1.0f}, {L"f",L"F",1.0f}, {L"g",L"G",1.0f}},
            {{L"shift",L"Shift",1.95f}, {L"z",L"Z",1.0f}, {L"x",L"X",1.0f}, {L"c",L"C",1.0f}, {L"v",L"V",1.0f}},
            {{L"ctrl",L"Ctrl",1.25f}, {L"alt",L"Alt",1.25f}, {L"space",L"Space",3.8f}}
        };
    } else {
        rows = {
            {{L"1",L"1",1.0f},{L"2",L"2",1.0f},{L"3",L"3",1.0f},{L"4",L"4",1.0f},{L"5",L"5",1.0f},{L"6",L"6",1.0f},{L"7",L"7",1.0f},{L"8",L"8",1.0f},{L"9",L"9",1.0f},{L"0",L"0",1.0f}},
            {{L"tab",L"Tab",1.2f},{L"q",L"Q",1.0f},{L"w",L"W",1.0f},{L"e",L"E",1.0f},{L"r",L"R",1.0f},{L"t",L"T",1.0f},{L"y",L"Y",1.0f},{L"u",L"U",1.0f},{L"i",L"I",1.0f},{L"o",L"O",1.0f},{L"p",L"P",1.0f},{L"[",L"[",1.0f},{L"]",L"]",1.0f}},
            {{L"caps",L"Caps",1.45f},{L"a",L"A",1.0f},{L"s",L"S",1.0f},{L"d",L"D",1.0f},{L"f",L"F",1.0f},{L"g",L"G",1.0f},{L"h",L"H",1.0f},{L"j",L"J",1.0f},{L"k",L"K",1.0f},{L"l",L"L",1.0f}},
            {{L"shift",L"Shift",1.8f},{L"z",L"Z",1.0f},{L"x",L"X",1.0f},{L"c",L"C",1.0f},{L"v",L"V",1.0f},{L"b",L"B",1.0f},{L"n",L"N",1.0f},{L"m",L"M",1.0f}},
            {{L"ctrl",L"Ctrl",1.2f},{L"alt",L"Alt",1.2f},{L"space",L"Space",4.4f}}
        };
    }

    for (const auto& row : rows) {
        float cx = x;
        for (const auto& kd : row) {
            float kw = kd.u * unitW;
            drawKey(cx, cy, kw, keyH, kd.id, kd.cap, false);
            cx += kw + keyGap;
        }
        cy += keyH + keyGap;
    }

    // Mouse schematic on the right
    if (hasMouse) {
        float mx = x + kbW + gapKbMouse;
        float my = y + 4.0f;
        float mw = 74.0f;
        float mh = 114.0f;
        float bodyX = mx + (mouseAreaW - mw) * 0.5f + 16.0f;
        if (bodyX + mw > x + totalW - 4.0f) bodyX = x + totalW - mw - 6.0f;
        float bodyY = my + 24.0f;

        // Body outline
        GraphicsPath mBody;
        AddRoundRect(mBody, bodyX, bodyY, mw, mh, 32.0f);
        SolidBrush mFill(Color(150, 32, 25, 44));
        Pen mBorder(Color(170, 170, 140, 224), 1.4f);
        g.FillPath(&mFill, &mBody);

        // Left button highlight sector
        bool lBound = km.count(L"mouseleft") > 0;
        bool rBound = km.count(L"mouseright") > 0;
        bool mBound = km.count(L"mousemiddle") > 0;
        bool s2Bound = km.count(L"mouseside2") > 0;
        bool s1Bound = km.count(L"mouseside1") > 0;

        g.SetClip(&mBody);
        if (lBound) {
            SolidBrush lb(Color(175, 118, 78, 185));
            g.FillRectangle(&lb, bodyX, bodyY, mw * 0.5f, mh * 0.44f);
        }
        if (rBound) {
            SolidBrush rb(Color(175, 92, 132, 210));
            g.FillRectangle(&rb, bodyX + mw * 0.5f, bodyY, mw * 0.5f, mh * 0.44f);
        }
        Pen splitPen(Color(135, 185, 139, 255), 1.1f);
        g.DrawLine(&splitPen, bodyX + mw * 0.5f, bodyY, bodyX + mw * 0.5f, bodyY + mh * 0.44f);
        g.DrawLine(&splitPen, bodyX, bodyY + mh * 0.44f, bodyX + mw, bodyY + mh * 0.44f);
        g.ResetClip();
        g.DrawPath(&mBorder, &mBody);

        // Scroll wheel
        GraphicsPath whPath;
        AddRoundRect(whPath, bodyX + mw * 0.5f - 5.5f, bodyY + 13.0f, 11.0f, 22.0f, 5.0f);
        SolidBrush whBg(mBound ? Color(245, 255, 206, 102) : Color(190, 56, 46, 76));
        g.FillPath(&whBg, &whPath);
        g.DrawPath(&mBorder, &whPath);

        // Side buttons (left edge)
        GraphicsPath s2Path, s1Path;
        AddRoundRect(s2Path, bodyX - 4.5f, bodyY + 42.0f, 6.5f, 17.0f, 3.0f);
        AddRoundRect(s1Path, bodyX - 4.5f, bodyY + 63.0f, 6.5f, 17.0f, 3.0f);
        SolidBrush s2Bg(s2Bound ? Color(245, 185, 139, 255) : Color(170, 56, 46, 76));
        SolidBrush s1Bg(s1Bound ? Color(245, 185, 139, 255) : Color(170, 56, 46, 76));
        g.FillPath(&s2Bg, &s2Path);
        g.FillPath(&s1Bg, &s1Path);

        // Callouts cleanly placed around mouse
        Pen callPen(Color(180, 210, 175, 255), 1.1f);
        SolidBrush callTitle(Color(255, 255, 222, 142));
        SolidBrush callText(Color(245, 236, 234, 248));

        auto drawCallout = [&](float px, float py, float tx, float ty, bool alignRight, const std::wstring& title, const std::wstring& desc) {
            g.DrawLine(&callPen, px, py, tx, ty);
            SolidBrush dot(Color(255, 255, 222, 142));
            g.FillEllipse(&dot, px - 2.5f, py - 2.5f, 5.0f, 5.0f);
            StringFormat sf;
            sf.SetAlignment(alignRight ? StringAlignmentFar : StringAlignmentNear);
            std::wstring full = title + L" " + desc;
            RectF r = alignRight ? RectF(mx - 4.0f, ty - 8.0f, (tx - mx) + 2.0f, 18.0f)
                                 : RectF(tx + 3.0f, ty - 8.0f, (x + totalW - tx) - 4.0f, 18.0f);
            sf.SetTrimming(StringTrimmingEllipsisCharacter);
            sf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(full.c_str(), (int)full.size(), &mDescFont, r, &sf, &callText);
        };

        // Top callouts above/sides
        if (lBound) {
            drawCallout(bodyX + 16.0f, bodyY + 12.0f, bodyX - 4.0f, bodyY - 12.0f, true, L"左键", km.at(L"mouseleft"));
        }
        if (rBound) {
            // Put right click label below-right or top-right cleanly inside mouseArea
            float ly = bodyY - 12.0f;
            g.DrawLine(&callPen, bodyX + mw - 16.0f, bodyY + 12.0f, bodyX + mw - 4.0f, ly);
            SolidBrush dot(Color(255, 130, 196, 255));
            g.FillEllipse(&dot, bodyX + mw - 18.5f, bodyY + 9.5f, 5.0f, 5.0f);
            std::wstring txt = L"右键 " + km.at(L"mouseright");
            StringFormat sf; sf.SetAlignment(StringAlignmentNear); sf.SetFormatFlags(StringFormatFlagsNoWrap);
            g.DrawString(txt.c_str(), (int)txt.size(), &mDescFont, RectF(bodyX + mw * 0.52f, ly - 8.0f, (x + totalW - (bodyX + mw * 0.52f)), 18.0f), &sf, &callText);
        }
        if (s2Bound) {
            drawCallout(bodyX - 4.0f, bodyY + 50.0f, bodyX - 14.0f, bodyY + 46.0f, true, L"侧前", km.at(L"mouseside2"));
        }
        if (s1Bound) {
            drawCallout(bodyX - 4.0f, bodyY + 71.0f, bodyX - 14.0f, bodyY + 74.0f, true, L"侧后", km.at(L"mouseside1"));
        }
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

inline float MeasureAndDrawBlocks(
    Gdiplus::Graphics& g,
    const Sheet& sheet,
    float x, float y, float w,
    float basePx, bool draw, bool compact,
    ViewFilter filter
) {
    using namespace Gdiplus;
    float curY = y;
    Color ink(240, 234, 228, 244);
    Color muted(220, 184, 174, 200);
    Color accent(255, 185, 139, 255);
    Pen divPen(Color(70, 185, 139, 255), 1.0f);
    Pen rowPen(Color(38, 255, 255, 255), 1.0f);

    if (filter != ViewFilter::Text && !sheet.keymap.empty()) {
        float dh = DrawKeyMouseDiagram(g, sheet, x, curY, w, draw);
        curY += dh + 6.0f;
        if (filter == ViewFilter::Diagram) return curY - y;
    }

    if (filter == ViewFilter::Diagram && sheet.keymap.empty()) {
        // Fallback: if no keymap block exists, still show blocks
    } else if (filter == ViewFilter::Diagram) {
        return curY - y;
    }

    for (size_t i = 0; i < sheet.blocks.size(); ++i) {
        const auto& b = sheet.blocks[i];
        if (b.kind == BlockKind::H1) {
            if (compact && i == 0) continue;
            if (!compact && !sheet.keymap.empty() && i == 0) continue; // diagram already at top
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 1.38f, true, draw, Color(255, 245, 240, 255));
            curY += h + (compact ? 4.0f : 8.0f);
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
            curY += 5.0f;
            if (draw) g.DrawLine(&rowPen, x, curY, x + w, curY);
            curY += 6.0f;
        } else if (b.kind == BlockKind::ListItem) {
            if (draw) {
                SolidBrush dotBr(accent);
                g.FillEllipse(&dotBr, x + 3.0f, curY + basePx * 0.62f, 4.5f, 4.5f);
            }
            float h = FlowSpans(g, b.cells[0], x + 14.0f, curY, w - 14.0f, basePx, false, draw, ink);
            if (draw) g.DrawLine(&rowPen, x, curY + h + 2.0f, x + w, curY + h + 2.0f);
            curY += h + (compact ? 4.0f : 6.0f);
        } else if (b.kind == BlockKind::TableRow) {
            size_t nc = (std::max<size_t>)(1, b.cells.size());
            float col0W = (nc == 2) ? w * 0.42f : w / (float)nc;
            float maxRowH = 0.0f;
            float cx = x;
            for (size_t c = 0; c < nc; ++c) {
                float cw = (nc == 2) ? (c == 0 ? col0W - 8.0f : (w - col0W)) : (w / (float)nc - 6.0f);
                Color tc = b.isTableHeader ? accent : ink;
                float ch = FlowSpans(g, b.cells[c], cx, curY, cw, b.isTableHeader ? basePx * 0.88f : basePx, b.isTableHeader, draw, tc);
                maxRowH = (std::max)(maxRowH, ch);
                cx += (nc == 2 && c == 0) ? col0W : (w / (float)nc);
            }
            if (draw) {
                Pen& p = b.isTableHeader ? divPen : rowPen;
                g.DrawLine(&p, x, curY + maxRowH + 2.0f, x + w, curY + maxRowH + 2.0f);
            }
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
        outW = 940;
        outH = 620;
        return;
    }
    if (sheets.empty() || st.selectedIdx < 0 || st.selectedIdx >= (int)sheets.size()) {
        outW = 360;
        outH = 120;
        return;
    }
    const Sheet& sh = sheets[st.selectedIdx];
    outW = sh.keymap.empty() ? (std::min)(sh.width, 400) : (std::max)(sh.width, 480);

    HDC hdc = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(hdc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 1;
    bmi.bmiHeader.biHeight = -1;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, hbm);
    {
        Gdiplus::Graphics g(mem);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        float contentH = MeasureAndDrawBlocks(g, sh, 14.0f, 38.0f, (float)(outW - 28), 11.5f, false, true, st.viewFilter);
        int maxH = (int)(GetSystemMetrics(SM_CYSCREEN) * 0.78f);
        outH = (std::min)(maxH, (std::max)(120, (int)std::ceil(contentH + 46.0f)));
    }
    SelectObject(mem, old);
    DeleteObject(hbm);
    DeleteDC(mem);
    ReleaseDC(nullptr, hdc);
}

inline void RenderWindow(HWND hwnd, const std::vector<Sheet>& sheets, RenderState& st) {
    using namespace Gdiplus;
    int W = 0, H = 0;
    ComputeWindowSize(sheets, st, W, H);
    st.hitRects.clear();

    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdcScreen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBm = SelectObject(hdcMem, hbm);

    {
        Graphics g(hdcMem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(Color(0, 0, 0, 0));

        GraphicsPath bgPath;
        AddRoundRect(bgPath, 1.5f, 1.5f, W - 3.0f, H - 3.0f, 12.0f);
        SolidBrush bgBrush(st.browseMode ? Color(242, 24, 19, 32) : Color(208, 20, 16, 28));
        g.FillPath(&bgBrush, &bgPath);
        Pen borderPen(Color(155, 185, 139, 255), 1.4f);
        g.DrawPath(&borderPen, &bgPath);

        FontFamily ff(L"Microsoft YaHei UI");
        Font titleFont(&ff, 13.0f, FontStyleBold, UnitPixel);
        Font subFont(&ff, 10.5f, FontStyleRegular, UnitPixel);
        Font itemFont(&ff, 12.5f, FontStyleRegular, UnitPixel);
        Font itemBold(&ff, 12.5f, FontStyleBold, UnitPixel);

        if (st.browseMode) {
            const float sideW = 206.0f;
            GraphicsPath sidePath;
            AddRoundRect(sidePath, 8.0f, 8.0f, sideW - 12.0f, H - 16.0f, 9.0f);
            SolidBrush sideBg(Color(230, 34, 26, 43));
            g.FillPath(&sideBg, &sidePath);

            SolidBrush logoBr(Color(255, 185, 139, 255));
            g.DrawString(L"KEYVEIL · 键位浮层", -1, &titleFont, PointF(18.0f, 18.0f), &logoBr);
            SolidBrush hintBr(Color(180, 179, 167, 192));
            g.DrawString(L"Alt+/ 总览 · F9 隐显 · F10 视图", -1, &subFont, PointF(18.0f, 38.0f), &hintBr);

            float iy = 64.0f;
            for (int idx = 0; idx < (int)sheets.size() && iy + 36.0f < H - 16.0f; ++idx) {
                RectF r(14.0f, iy, sideW - 24.0f, 34.0f);
                bool active = (idx == st.selectedIdx);
                if (active) {
                    GraphicsPath ap;
                    AddRoundRect(ap, r.X, r.Y, r.Width, r.Height, 6.0f);
                    SolidBrush abFill(Color(65, 185, 139, 255));
                    g.FillPath(&abFill, &ap);
                    Pen apPen(Color(140, 185, 139, 255), 1.0f);
                    g.DrawPath(&apPen, &ap);
                }
                SolidBrush tb(active ? Color(255, 255, 255, 255) : Color(220, 215, 206, 228));
                StringFormat sf;
                sf.SetLineAlignment(StringAlignmentCenter);
                sf.SetTrimming(StringTrimmingEllipsisCharacter);
                sf.SetFormatFlags(StringFormatFlagsNoWrap);
                RectF tr(r.X + 10.0f, r.Y, r.Width - 16.0f, r.Height);
                g.DrawString(sheets[idx].title.c_str(), -1, active ? &itemBold : &itemFont, tr, &sf, &tb);
                st.hitRects.push_back({r, 1, idx});
                iy += 38.0f;
            }

            // View Filter tabs + Action buttons on top bar
            struct TabDef { const wchar_t* label; int id; float w; };
            TabDef tabs[3] = { {L"全部", 0, 50.0f}, {L"键鼠透视", 1, 68.0f}, {L"出招/说明", 2, 72.0f} };
            float tx = sideW + 14.0f;
            for (const auto& tbDef : tabs) {
                RectF tr(tx, 14.0f, tbDef.w, 26.0f);
                bool sel = ((int)st.viewFilter == tbDef.id);
                GraphicsPath tp; AddRoundRect(tp, tr.X, tr.Y, tr.Width, tr.Height, 6.0f);
                SolidBrush bg(sel ? Color(145, 185, 139, 255) : Color(95, 48, 38, 62));
                g.FillPath(&bg, &tp);
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                SolidBrush fg(sel ? Color(255, 20, 14, 28) : Color(220, 220, 212, 234));
                g.DrawString(tbDef.label, -1, &subFont, tr, &cf, &fg);
                st.hitRects.push_back({tr, 4, tbDef.id});
                tx += tbDef.w + 6.0f;
            }

            RectF btnPin(W - 188.0f, 14.0f, 108.0f, 26.0f);
            RectF btnClose(W - 72.0f, 14.0f, 56.0f, 26.0f);
            {
                GraphicsPath p1; AddRoundRect(p1, btnPin.X, btnPin.Y, btnPin.Width, btnPin.Height, 6.0f);
                SolidBrush b1(Color(75, 185, 139, 255));
                Pen pen1(Color(165, 185, 139, 255), 1.0f);
                g.FillPath(&b1, &p1); g.DrawPath(&pen1, &p1);
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                SolidBrush tb(Color(255, 240, 232, 255));
                g.DrawString(L"钉在游戏角落", -1, &subFont, btnPin, &cf, &tb);
                st.hitRects.push_back({btnPin, 2, 0});
            }
            {
                GraphicsPath p2; AddRoundRect(p2, btnClose.X, btnClose.Y, btnClose.Width, btnClose.Height, 6.0f);
                SolidBrush b2(Color(120, 60, 48, 74));
                g.FillPath(&b2, &p2);
                StringFormat cf; cf.SetAlignment(StringAlignmentCenter); cf.SetLineAlignment(StringAlignmentCenter);
                SolidBrush tb(Color(235, 225, 220, 235));
                g.DrawString(L"收起", -1, &subFont, btnClose, &cf, &tb);
                st.hitRects.push_back({btnClose, 3, 0});
            }

            float contentX = sideW + 14.0f;
            float contentY = 50.0f;
            float contentW = W - contentX - 20.0f;
            float contentH = H - contentY - 16.0f;
            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                float totalH = MeasureAndDrawBlocks(g, sheets[st.selectedIdx], contentX, contentY, contentW, 13.0f, false, false, st.viewFilter);
                st.maxScrollY = (std::max)(0, (int)std::ceil(totalH - contentH));
                st.scrollY = (std::max)(0, (std::min)(st.scrollY, st.maxScrollY));

                g.SetClip(RectF(contentX - 4.0f, contentY, contentW + 10.0f, contentH));
                MeasureAndDrawBlocks(g, sheets[st.selectedIdx], contentX, contentY - (float)st.scrollY, contentW, 13.0f, true, false, st.viewFilter);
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
            SolidBrush tb(Color(245, 240, 234, 255));
            g.DrawString(title.c_str(), -1, &titleFont, PointF(14.0f, 10.0f), &tb);

            StringFormat rf; rf.SetAlignment(StringAlignmentFar);
            SolidBrush hb(Color(170, 185, 172, 204));
            g.DrawString(L"F9 隐显 · F10 切换视图 · Alt+/ 全览", -1, &subFont, PointF(W - 12.0f, 12.0f), &rf, &hb);

            Pen topDiv(Color(75, 185, 139, 255), 1.0f);
            g.DrawLine(&topDiv, 12.0f, 32.0f, W - 12.0f, 32.0f);

            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                g.SetClip(RectF(8.0f, 36.0f, W - 16.0f, H - 44.0f));
                MeasureAndDrawBlocks(g, sheets[st.selectedIdx], 14.0f, 38.0f, (float)(W - 28), 11.5f, true, true, st.viewFilter);
                g.ResetClip();
            }
        }
    }

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    POINT ptDst{ (sw - W) / 2, (sh - H) / 2 };
    if (!st.browseMode && !sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
        const std::wstring& pos = sheets[st.selectedIdx].position;
        if (pos == L"top-right") ptDst = { sw - W - 18, 18 };
        else if (pos == L"bottom-left") ptDst = { 18, sh - H - 18 };
        else if (pos == L"top-left") ptDst = { 18, 18 };
        else if (pos == L"center") ptDst = { (sw - W) / 2, (sh - H) / 2 };
        else ptDst = { sw - W - 18, sh - H - 18 };
    }

    POINT ptSrc{ 0, 0 };
    SIZE sz{ W, H };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(hwnd, hdcScreen, &ptDst, &sz, hdcMem, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(hdcMem, oldBm);
    DeleteObject(hbm);
    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);
}

} // namespace keyveil
