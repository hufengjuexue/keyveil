#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
#include "md_parser.hpp"

namespace keyveil {

struct HudPosPref {
    bool customPos = false;
    int x = 0;
    int y = 0;
    int opacity = 225; // 80..255
};

struct HudState {
    int selectedIdx = 0;
    int pageIdx = 0;
    int hudStyle = 0; // 0 = KeyClu minimal sheet, 1 = OverKeys frameless keycaps
    int kbLayout = 68; // 68 = 65% (68-key), 84 = 75% (84-key)
    int panelAlpha = 78; // 45..98 (%)
    bool unlockedMove = false;
    bool watchAuto = false;
    int peekKeyMode = 0; // 0=off, 1=~, 2=LAlt, 3=CapsLock
    std::map<std::wstring, HudPosPref> posPrefs;
};

inline bool IsMoveOrBasicKey(const std::wstring& k) {
    static const std::set<std::wstring> s = {
        L"w", L"a", L"s", L"d", L"shift", L"space", L"tab", L"ctrl", L"alt", L"g",
        L"up", L"down", L"left", L"right"
    };
    return s.count(k) > 0;
}

inline std::wstring ShortHudKeyCap(const std::wstring& k) {
    static const std::map<std::wstring, std::wstring> m = {
        {L"mouseleft", L"左键"}, {L"mouseright", L"右键"}, {L"mousemiddle", L"中键"},
        {L"mouseside1", L"侧后"}, {L"mouseside2", L"侧前"},
        {L"pada", L"A"}, {L"padb", L"B"}, {L"padx", L"X"}, {L"pady", L"Y"},
        {L"padlb", L"LB"}, {L"padrb", L"RB"}, {L"padlt", L"LT"}, {L"padrt", L"RT"},
        {L"padl3", L"L3"}, {L"padr3", L"R3"}, {L"paddpad", L"十字"},
        {L"padstart", L"Menu"}, {L"padback", L"View"},
        {L"backspace", L"Back"}, {L"space", L"Space"}, {L"shift", L"Shift"},
        {L"rshift", L"RShift"}, {L"ctrl", L"Ctrl"}, {L"alt", L"Alt"},
        {L"tab", L"Tab"}, {L"esc", L"Esc"}, {L"enter", L"Enter"}
    };
    auto it = m.find(k);
    if (it != m.end()) return it->second;
    std::wstring u = k;
    for (auto& ch : u) ch = (wchar_t)towupper(ch);
    return u;
}

inline std::wstring PeekModeShort(int mode) {
    switch (mode) {
        case 1: return L"~ 偷看";
        case 2: return L"LAlt 偷看";
        case 3: return L"Caps 偷看";
        default: return L"Alt+/ 展开";
    }
}

class D2DHudRenderer {
public:
    ~D2DHudRenderer() { Release(); }

    bool Init() {
        if (d2d_) return true;
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_))) return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw_)))) return false;

        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f,
            D2D1_RENDER_TARGET_USAGE_NONE,
            D2D1_FEATURE_LEVEL_DEFAULT);
        if (FAILED(d2d_->CreateDCRenderTarget(&props, &rt_))) return false;
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        dw_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13.0f, L"zh-cn", &fmtTitle_);
        dw_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"zh-cn", &fmtBody_);
        dw_->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"zh-cn", &fmtCapVal_);
        dw_->CreateTextFormat(L"Cascadia Mono", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.5f, L"en-us", &fmtMono_);
        dw_->CreateTextFormat(L"Cascadia Mono", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 9.5f, L"en-us", &fmtTiny_);

        if (fmtTitle_) fmtTitle_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (fmtBody_) fmtBody_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (fmtCapVal_) fmtCapVal_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (fmtMono_) fmtMono_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (fmtTiny_) fmtTiny_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

        return true;
    }

    void Release() {
        auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
        rel(fmtTiny_); rel(fmtMono_); rel(fmtCapVal_); rel(fmtBody_); rel(fmtTitle_);
        rel(rt_); rel(dw_); rel(d2d_);
    }

    void Render(HWND hwnd, const std::vector<Sheet>& sheets, const HudState& st) {
        if (!Init() || sheets.empty()) return;
        int sIdx = (std::max)(0, (std::min)(st.selectedIdx, (int)sheets.size() - 1));
        const Sheet& sh = sheets[sIdx];
        int pIdx = sh.pages.empty() ? 0 : (std::max)(0, (std::min)(st.pageIdx, (int)sh.pages.size() - 1));
        const SheetPage* pg = sh.pages.empty() ? nullptr : &sh.pages[pIdx];

        // Collect ordered key pairs (mouse & combat keys first, then movement)
        std::vector<std::pair<std::wstring, std::wstring>> entries;
        if (pg) {
            static const std::vector<std::wstring> kOrder = {
                L"mouseleft", L"mouseright", L"mousemiddle", L"mouseside2", L"mouseside1",
                L"q", L"e", L"r", L"f", L"x", L"c", L"v", L"z", L"b", L"t", L"g",
                L"1", L"2", L"3", L"4", L"5", L"6", L"f1", L"f2", L"f3",
                L"u", L"i", L"o", L"p", L"j", L"k", L"l", L"[", L"]",
                L"w", L"a", L"s", L"d", L"shift", L"space", L"tab", L"ctrl", L"alt",
                L"padlt", L"padrt", L"padlb", L"padrb", L"pada", L"padb", L"padx", L"pady", L"padl3", L"padr3", L"paddpad"
            };
            std::set<std::wstring> seen;
            for (const auto& k : kOrder) {
                auto it = pg->keymap.find(k);
                if (it != pg->keymap.end() && !it->second.empty()) {
                    entries.push_back({k, it->second});
                    seen.insert(k);
                }
            }
            for (const auto& kv : pg->keymap) {
                if (!seen.count(kv.first) && !kv.second.empty()) {
                    entries.push_back({kv.first, kv.second});
                }
            }
        }

        // Extract concise combo/tip lines (allow up to 12 lines when sheet has no keymap, e.g. Vim cheatsheet)
        const size_t maxTips = entries.empty() ? 12 : 2;
        std::vector<std::wstring> tipLines;
        if (pg) {
            for (const auto& b : pg->blocks) {
                if (b.kind == BlockKind::ListItem || (b.kind == BlockKind::TableRow && !b.isTableHeader)) {
                    std::wstring line;
                    for (size_t ci = 0; ci < b.cells.size(); ++ci) {
                        if (ci > 0) line += L"  ·  ";
                        for (const auto& sp : b.cells[ci]) {
                            if (sp.kind == InlineKind::Arrow) {
                                line += (sp.angleDeg == 0 ? L"→" : sp.angleDeg == 90 ? L"↓" : sp.angleDeg == 180 ? L"←" : sp.angleDeg == -90 ? L"↑" : L"↘");
                            } else {
                                line += sp.text;
                            }
                        }
                    }
                    line = Trim(line);
                    if (!line.empty()) {
                        tipLines.push_back(line);
                        if (tipLines.size() >= maxTips) break;
                    }
                }
            }
        }

        int winW = 424;
        int winH = 180;
        if (st.hudStyle == 1 && !entries.empty()) {
            // Style B: OverKeys frameless tactile keycap grid
            int count = (std::min)(20, (int)entries.size());
            const int cols = (std::max)(1, (std::min)(5, count));
            const int cellW = 74;
            const int cellH = 44;
            const int gap = 5;
            int rows = (count + cols - 1) / cols;
            int topBar = st.unlockedMove ? 26 : 0;
            winW = cols * cellW + (cols - 1) * gap + 8;
            winH = topBar + rows * cellH + (rows - 1) * gap + 8;
        } else {
            // Style A: KeyClu x Win11 minimal monochrome frosted sheet
            int showCount = (std::min)(16, (int)entries.size());
            int rows = (showCount + 1) / 2;
            winW = 428;
            int tipsH = tipLines.empty() ? 0 : ((rows > 0 ? 14 : 4) + (int)tipLines.size() * 22);
            int keyGridH = rows > 0 ? (rows * 26 + 8) : (tipLines.empty() ? 30 : 0);
            winH = 44 + keyGridH + tipsH + 14;
        }

        // Create 32bpp DIB for UpdateLayeredWindow
        HDC screenDC = GetDC(nullptr);
        HDC memDC = CreateCompatibleDC(screenDC);
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = winW;
        bmi.bmiHeader.biHeight = -winH;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ oldBmp = SelectObject(memDC, bmp);
        memset(bits, 0, (size_t)winW * winH * 4);

        RECT rc = { 0, 0, winW, winH };
        if (SUCCEEDED(rt_->BindDC(memDC, &rc))) {
            rt_->BeginDraw();
            rt_->Clear(D2D1::ColorF(0, 0, 0, 0));

            if (st.hudStyle == 1 && !entries.empty()) {
                DrawOverKeysStyle(winW, winH, entries, st);
            } else {
                DrawKeyCluStyle(winW, winH, sh, pg, entries, tipLines, st);
            }
            rt_->EndDraw();
        }

        // Position & Alpha
        int opacity = 228;
        auto itPref = st.posPrefs.find(sh.id);
        if (itPref != st.posPrefs.end()) opacity = (std::max)(80, (std::min)(255, itPref->second.opacity));

        POINT ptPos = ComputeWindowPos(sh, st, winW, winH);
        SIZE sz = { winW, winH };
        POINT ptSrc = { 0, 0 };
        BLENDFUNCTION bf{};
        bf.BlendOp = AC_SRC_OVER;
        bf.SourceConstantAlpha = (BYTE)opacity;
        bf.AlphaFormat = AC_SRC_ALPHA;

        UpdateLayeredWindow(hwnd, screenDC, &ptPos, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);
    }

private:
    ID2D1Factory* d2d_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1DCRenderTarget* rt_ = nullptr;
    IDWriteTextFormat* fmtTitle_ = nullptr;
    IDWriteTextFormat* fmtBody_ = nullptr;
    IDWriteTextFormat* fmtCapVal_ = nullptr;
    IDWriteTextFormat* fmtMono_ = nullptr;
    IDWriteTextFormat* fmtTiny_ = nullptr;

    ID2D1SolidColorBrush* Brush(float r, float g, float b, float a) {
        ID2D1SolidColorBrush* br = nullptr;
        rt_->CreateSolidColorBrush(D2D1::ColorF(r, g, b, a), &br);
        return br;
    }

    float MeasureWidth(const std::wstring& txt, IDWriteTextFormat* fmt) {
        if (txt.empty() || !dw_ || !fmt) return 0.0f;
        IDWriteTextLayout* layout = nullptr;
        if (FAILED(dw_->CreateTextLayout(txt.c_str(), (UINT32)txt.size(), fmt, 400.0f, 30.0f, &layout))) return 0.0f;
        DWRITE_TEXT_METRICS m{};
        layout->GetMetrics(&m);
        layout->Release();
        return m.widthIncludingTrailingWhitespace;
    }

    void DrawTextLine(const std::wstring& txt, IDWriteTextFormat* fmt, const D2D1_RECT_F& r,
                      ID2D1Brush* br, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        if (txt.empty() || !dw_ || !fmt || !br) return;
        IDWriteTextLayout* layout = nullptr;
        float w = (std::max)(1.0f, r.right - r.left);
        float h = (std::max)(1.0f, r.bottom - r.top);
        if (FAILED(dw_->CreateTextLayout(txt.c_str(), (UINT32)txt.size(), fmt, w, h, &layout))) return;
        layout->SetTextAlignment(align);
        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        IDWriteInlineObject* ell = nullptr;
        dw_->CreateEllipsisTrimmingSign(fmt, &ell);
        layout->SetTrimming(&trim, ell);
        rt_->DrawTextLayout(D2D1::Point2F(r.left, r.top), layout, br);
        if (ell) ell->Release();
        layout->Release();
    }

    // Style A: KeyClu x Win11 ultra-clean monochrome frosted sheet
    void DrawKeyCluStyle(int W, int H, const Sheet& sh, const SheetPage* pg,
                         const std::vector<std::pair<std::wstring, std::wstring>>& entries,
                         const std::vector<std::wstring>& tipLines, const HudState& st) {
        auto* brBg = Brush(0.086f, 0.086f, 0.098f, 0.86f);
        auto* brBorder = st.unlockedMove ? Brush(0.85f, 0.85f, 0.88f, 0.55f) : Brush(1.0f, 1.0f, 1.0f, 0.12f);
        auto* brHair = Brush(1.0f, 1.0f, 1.0f, 0.08f);
        auto* brT1 = Brush(0.96f, 0.96f, 0.98f, 0.96f);
        auto* brT2 = Brush(0.84f, 0.84f, 0.88f, 0.82f);
        auto* brT3 = Brush(0.68f, 0.68f, 0.74f, 0.48f);
        auto* brKbdBg = Brush(1.0f, 1.0f, 1.0f, 0.105f);
        auto* brKbdBd = Brush(1.0f, 1.0f, 1.0f, 0.16f);

        D2D1_ROUNDED_RECT bgRr = D2D1::RoundedRect(D2D1::RectF(1.0f, 1.0f, (float)W - 1.0f, (float)H - 1.0f), 10.0f, 10.0f);
        rt_->FillRoundedRectangle(bgRr, brBg);
        rt_->DrawRoundedRectangle(bgRr, brBorder, 1.0f);

        // Header line
        std::wstring title = sh.title;
        if (pg && sh.pages.size() > 1 && !pg->name.empty()) title += L" · " + pg->name;
        DrawTextLine(title, fmtTitle_, D2D1::RectF(16, 10, W - 150.0f, 34), brT1);

        std::wstring meta = st.unlockedMove ? L"拖拽移动 · 滚轮调透 · F8 锁定" : (PeekModeShort(st.peekKeyMode) + L" · F8 移动");
        DrawTextLine(meta, fmtTiny_, D2D1::RectF(W - 180.0f, 10, W - 16.0f, 34), brT3, DWRITE_TEXT_ALIGNMENT_TRAILING);
        rt_->DrawLine(D2D1::Point2F(16, 39), D2D1::Point2F(W - 16.0f, 39), brHair, 1.0f);

        // 2-column clean aligned table
        float y = 47.0f;
        int showCount = (std::min)(16, (int)entries.size());
        float colW = (W - 32.0f - 22.0f) / 2.0f;
        for (int i = 0; i < showCount; ++i) {
            int col = i % 2;
            int row = i / 2;
            float cx = 16.0f + col * (colW + 22.0f);
            float cy = y + row * 26.0f;

            std::wstring capTxt = ShortHudKeyCap(entries[i].first);
            float kw = (std::max)(22.0f, MeasureWidth(capTxt, fmtMono_) + 12.0f);
            float kx = cx + colW - kw;

            // Function name left
            DrawTextLine(entries[i].second, fmtBody_, D2D1::RectF(cx, cy, kx - 6.0f, cy + 22.0f), brT2);

            // Keycap pill right
            D2D1_ROUNDED_RECT krr = D2D1::RoundedRect(D2D1::RectF(kx, cy + 1.5f, cx + colW, cy + 20.5f), 4.0f, 4.0f);
            rt_->FillRoundedRectangle(krr, brKbdBg);
            rt_->DrawRoundedRectangle(krr, brKbdBd, 1.0f);
            DrawTextLine(capTxt, fmtMono_, D2D1::RectF(kx, cy + 1.0f, cx + colW, cy + 21.0f), brT1, DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        if (showCount == 0 && tipLines.empty()) {
            DrawTextLine(L"暂无键位，按 Alt+/ 展开面板录入", fmtBody_, D2D1::RectF(16, y, W - 16.0f, y + 24), brT3);
        }

        // Bottom concise tips (or full cheatsheet rows when keymap is empty)
        if (!tipLines.empty()) {
            float fy = y;
            if (showCount > 0) {
                fy += ((showCount + 1) / 2) * 26.0f + 6.0f;
                rt_->DrawLine(D2D1::Point2F(16, fy), D2D1::Point2F(W - 16.0f, fy), brHair, 1.0f);
                fy += 6.0f;
            }
            for (const auto& tl : tipLines) {
                DrawTextLine(tl, showCount > 0 ? fmtTiny_ : fmtBody_, D2D1::RectF(16, fy, W - 16.0f, fy + 20), brT2);
                fy += 22.0f;
            }
        }

        brBg->Release(); brBorder->Release(); brHair->Release();
        brT1->Release(); brT2->Release(); brT3->Release();
        brKbdBg->Release(); brKbdBd->Release();
    }

    // Style B: OverKeys frameless floating tactile keycaps (zero outer box!)
    void DrawOverKeysStyle(int W, int H, const std::vector<std::pair<std::wstring, std::wstring>>& entries, const HudState& st) {
        (void)H;
        auto* brDarkBg = Brush(0.09f, 0.09f, 0.11f, 0.80f);
        auto* brDarkBd = Brush(1.0f, 1.0f, 1.0f, 0.12f);
        auto* brDarkK = Brush(0.76f, 0.76f, 0.82f, 0.45f);
        auto* brDarkV = Brush(0.95f, 0.95f, 0.98f, 0.92f);

        auto* brHiBg = Brush(0.86f, 0.865f, 0.89f, 0.92f);
        auto* brHiBd = Brush(1.0f, 1.0f, 1.0f, 0.95f);
        auto* brHiK = Brush(0.10f, 0.10f, 0.13f, 0.56f);
        auto* brHiV = Brush(0.08f, 0.08f, 0.10f, 0.98f);

        float topY = 4.0f;
        if (st.unlockedMove) {
            D2D1_ROUNDED_RECT bar = D2D1::RoundedRect(D2D1::RectF(4, 2, W - 4.0f, 22), 5.0f, 5.0f);
            rt_->FillRoundedRectangle(bar, brDarkBg);
            rt_->DrawRoundedRectangle(bar, brHiBd, 1.0f);
            DrawTextLine(L"拖拽移动浮空键帽 · 滚轮调透明度 · F8 锁定", fmtTiny_, D2D1::RectF(10, 2, W - 10.0f, 22), brDarkV, DWRITE_TEXT_ALIGNMENT_CENTER);
            topY = 28.0f;
        }

        int count = (std::min)(20, (int)entries.size());
        const int cols = (std::max)(1, (std::min)(5, count));
        const float cellW = 74.0f;
        const float cellH = 44.0f;
        const float gap = 5.0f;

        for (int i = 0; i < count; ++i) {
            int col = i % cols;
            int row = i / cols;
            float x = 4.0f + col * (cellW + gap);
            float y = topY + row * (cellH + gap);

            bool isMove = IsMoveOrBasicKey(entries[i].first);
            D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(x, y, x + cellW, y + cellH), 7.0f, 7.0f);
            rt_->FillRoundedRectangle(rr, isMove ? brDarkBg : brHiBg);
            rt_->DrawRoundedRectangle(rr, isMove ? brDarkBd : brHiBd, 1.0f);

            std::wstring capTxt = ShortHudKeyCap(entries[i].first);
            DrawTextLine(capTxt, fmtTiny_, D2D1::RectF(x + 6, y + 3, x + cellW - 5, y + 18), isMove ? brDarkK : brHiK);
            DrawTextLine(entries[i].second, fmtCapVal_, D2D1::RectF(x + 6, y + 19, x + cellW - 5, y + cellH - 3), isMove ? brDarkV : brHiV);
        }

        brDarkBg->Release(); brDarkBd->Release(); brDarkK->Release(); brDarkV->Release();
        brHiBg->Release(); brHiBd->Release(); brHiK->Release(); brHiV->Release();
    }

    POINT ComputeWindowPos(const Sheet& sh, const HudState& st, int winW, int winH) {
        auto it = st.posPrefs.find(sh.id);
        if (it != st.posPrefs.end() && it->second.customPos) {
            return { it->second.x, it->second.y };
        }
        RECT wa{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        const int margin = 22;
        if (sh.position == L"top-left") return { wa.left + margin, wa.top + margin };
        if (sh.position == L"top-right") return { wa.right - winW - margin, wa.top + margin };
        if (sh.position == L"bottom-left") return { wa.left + margin, wa.bottom - winH - margin };
        if (sh.position == L"center") return { wa.left + (wa.right - wa.left - winW) / 2, wa.top + (wa.bottom - wa.top - winH) / 2 };
        return { wa.right - winW - margin, wa.bottom - winH - margin };
    }
};

} // namespace keyveil
