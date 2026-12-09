#pragma once
#include "md_parser.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace keyveil {

struct HitRect {
    Gdiplus::RectF rect;
    int kind = 0; // 1 = sheet item, 2 = pin/focus btn, 3 = close btn
    int index = -1;
};

struct RenderState {
    bool browseMode = true;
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

// Unified flow layout & optional draw for inline spans. Returns total height used.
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

    auto newLine = [&]() {
        x = startX;
        y += lineH;
    };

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
                StringFormat cf;
                cf.SetAlignment(StringAlignmentCenter);
                cf.SetLineAlignment(StringAlignmentCenter);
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
                StringFormat cf;
                cf.SetAlignment(StringAlignmentCenter);
                cf.SetLineAlignment(StringAlignmentCenter);
                g.DrawString(sp.text.c_str(), (int)sp.text.size(), &codeFont, RectF(x, py, w, h), &cf, &tb);
            }
            x += w + 4.0f;
        } else {
            const Font& f = (sp.kind == InlineKind::Bold) ? boldFont : regFont;
            Color col = (sp.kind == InlineKind::Bold) ? Color(255, 255, 255, 255) : textColor;
            // Word / char wrap cleanly for mixed CJK + Latin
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
                    fit = lo;
                    if (fit == 0) fit = 1;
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

inline float MeasureAndDrawBlocks(
    Gdiplus::Graphics& g,
    const Sheet& sheet,
    float x, float y, float w,
    float basePx, bool draw, bool compact
) {
    using namespace Gdiplus;
    float curY = y;
    Color ink(240, 234, 228, 244);
    Color muted(220, 184, 174, 200);
    Color accent(255, 185, 139, 255);
    Pen divPen(Color(70, 185, 139, 255), 1.0f);
    Pen rowPen(Color(38, 255, 255, 255), 1.0f);

    for (size_t i = 0; i < sheet.blocks.size(); ++i) {
        const auto& b = sheet.blocks[i];
        if (b.kind == BlockKind::H1) {
            if (compact && i == 0) continue; // compact mode renders title in header bar
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 1.38f, true, draw, Color(255, 245, 240, 255));
            curY += h + (compact ? 4.0f : 8.0f);
        } else if (b.kind == BlockKind::H2) {
            curY += (compact ? 6.0f : 12.0f);
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 1.02f, true, draw, accent);
            if (draw) g.DrawLine(&divPen, x, curY + h + 1.0f, x + w, curY + h + 1.0f);
            curY += h + (compact ? 5.0f : 8.0f);
        } else if (b.kind == BlockKind::H3) {
            curY += 4.0f;
            float h = FlowSpans(g, b.cells[0], x, curY, w, basePx * 0.96f, true, draw, muted);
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
        outW = 860;
        outH = 580;
        return;
    }
    if (sheets.empty() || st.selectedIdx < 0 || st.selectedIdx >= (int)sheets.size()) {
        outW = 340;
        outH = 120;
        return;
    }
    const Sheet& sh = sheets[st.selectedIdx];
    outW = sh.width;

    // Measure height offscreen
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
        float contentH = MeasureAndDrawBlocks(g, sh, 14.0f, 38.0f, (float)(outW - 28), 11.8f, false, true);
        int maxH = (int)(GetSystemMetrics(SM_CYSCREEN) * 0.72f);
        outH = (std::min)(maxH, (std::max)(110, (int)std::ceil(contentH + 46.0f)));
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
            const float sideW = 210.0f;
            // Sidebar panel
            GraphicsPath sidePath;
            AddRoundRect(sidePath, 8.0f, 8.0f, sideW - 12.0f, H - 16.0f, 9.0f);
            SolidBrush sideBg(Color(230, 34, 26, 43));
            g.FillPath(&sideBg, &sidePath);

            SolidBrush logoBr(Color(255, 185, 139, 255));
            g.DrawString(L"KEYVEIL · 键位浮层", -1, &titleFont, PointF(18.0f, 18.0f), &logoBr);
            SolidBrush hintBr(Color(180, 179, 167, 192));
            g.DrawString(L"Alt+/ 总览 · F9 隐显角落", -1, &subFont, PointF(18.0f, 38.0f), &hintBr);

            float iy = 64.0f;
            for (int idx = 0; idx < (int)sheets.size() && iy + 36.0f < H - 16.0f; ++idx) {
                RectF r(14.0f, iy, sideW - 24.0f, 34.0f);
                bool active = (idx == st.selectedIdx);
                if (active) {
                    GraphicsPath ap;
                    AddRoundRect(ap, r.X, r.Y, r.Width, r.Height, 6.0f);
                    SolidBrush ab(Color(180, 185, 139, 255));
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

            // Top action buttons on right pane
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

            // Content viewport
            float contentX = sideW + 14.0f;
            float contentY = 48.0f;
            float contentW = W - contentX - 20.0f;
            float contentH = H - contentY - 16.0f;
            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                float totalH = MeasureAndDrawBlocks(g, sheets[st.selectedIdx], contentX, contentY, contentW, 13.5f, false, false);
                st.maxScrollY = (std::max)(0, (int)std::ceil(totalH - contentH));
                st.scrollY = (std::max)(0, (std::min)(st.scrollY, st.maxScrollY));

                g.SetClip(RectF(contentX - 4.0f, contentY, contentW + 10.0f, contentH));
                MeasureAndDrawBlocks(g, sheets[st.selectedIdx], contentX, contentY - (float)st.scrollY, contentW, 13.5f, true, false);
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
            // Focused corner HUD
            std::wstring title = (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size())
                ? sheets[st.selectedIdx].title : L"Keyveil";
            SolidBrush tb(Color(245, 240, 234, 255));
            g.DrawString(title.c_str(), -1, &titleFont, PointF(14.0f, 10.0f), &tb);

            StringFormat rf; rf.SetAlignment(StringAlignmentFar);
            SolidBrush hb(Color(170, 185, 172, 204));
            g.DrawString(L"F9 隐显 · Alt+/ 切换", -1, &subFont, PointF(W - 12.0f, 12.0f), &rf, &hb);

            Pen topDiv(Color(75, 185, 139, 255), 1.0f);
            g.DrawLine(&topDiv, 12.0f, 32.0f, W - 12.0f, 32.0f);

            if (!sheets.empty() && st.selectedIdx >= 0 && st.selectedIdx < (int)sheets.size()) {
                g.SetClip(RectF(8.0f, 36.0f, W - 16.0f, H - 44.0f));
                MeasureAndDrawBlocks(g, sheets[st.selectedIdx], 14.0f, 38.0f, (float)(W - 28), 11.8f, true, true);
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
        else ptDst = { sw - W - 18, sh - H - 18 }; // bottom-right default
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
