#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include "Config.hpp"
#include "AppIndexer.hpp"

class MenuRenderer {
public:
    static inline Gdiplus::FontFamily* g_pFontDisplay = nullptr;
    static inline Gdiplus::FontFamily* g_pFontText = nullptr;
    static inline Gdiplus::FontFamily* g_pFontSmall = nullptr;
    static inline Gdiplus::FontFamily* g_pGlyphFamily = nullptr;

    static inline Gdiplus::Font* g_pTitleFont = nullptr;
    static inline Gdiplus::Font* g_pTabActiveFont = nullptr;
    static inline Gdiplus::Font* g_pTabInactiveFont = nullptr;
    static inline Gdiplus::Font* g_pTileFont = nullptr;
    static inline Gdiplus::Font* g_pAllAppsFont = nullptr;
    static inline Gdiplus::Font* g_pHintFont = nullptr;
    static inline Gdiplus::Font* g_pTooltipFont = nullptr;
    static inline Gdiplus::Font* g_pTooltipBoldFont = nullptr;
    static inline Gdiplus::Font* g_pMenuFont = nullptr;
    static inline Gdiplus::Font* g_pGlyphFont = nullptr;
    static inline Gdiplus::Font* g_pTooltipGlyphFont = nullptr;
    static inline Gdiplus::Font* g_pFooterGlyphFont = nullptr;
    static inline Gdiplus::Font* g_pFooterLabelFont = nullptr;

    static void InitFonts() {
        g_pFontDisplay = new Gdiplus::FontFamily(L"Segoe UI Variable Display");
        if (!g_pFontDisplay->IsAvailable()) {
            delete g_pFontDisplay;
            g_pFontDisplay = new Gdiplus::FontFamily(L"Segoe UI");
        }

        g_pFontText = new Gdiplus::FontFamily(L"Segoe UI Variable Text");
        if (!g_pFontText->IsAvailable()) {
            delete g_pFontText;
            g_pFontText = new Gdiplus::FontFamily(L"Segoe UI");
        }

        g_pFontSmall = new Gdiplus::FontFamily(L"Segoe UI Variable Small");
        if (!g_pFontSmall->IsAvailable()) {
            delete g_pFontSmall;
            g_pFontSmall = new Gdiplus::FontFamily(L"Segoe UI");
        }

        g_pGlyphFamily = new Gdiplus::FontFamily(L"Segoe Fluent Icons");
        if (!g_pGlyphFamily->IsAvailable()) {
            delete g_pGlyphFamily;
            g_pGlyphFamily = new Gdiplus::FontFamily(L"Segoe MDL2 Assets");
        }

        g_pTitleFont = new Gdiplus::Font(g_pFontDisplay, 12.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        g_pTabActiveFont = new Gdiplus::Font(g_pFontDisplay, 11.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
        g_pTabInactiveFont = new Gdiplus::Font(g_pFontDisplay, 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pAllAppsFont = new Gdiplus::Font(g_pFontDisplay, 10.2f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);

        g_pTileFont = new Gdiplus::Font(g_pFontText, 9.6f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pHintFont = new Gdiplus::Font(g_pFontText, 10.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pMenuFont = new Gdiplus::Font(g_pFontText, 10.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);

        g_pTooltipFont = new Gdiplus::Font(g_pFontSmall, 8.8f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pTooltipBoldFont = new Gdiplus::Font(g_pFontSmall, 9.2f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);

        g_pGlyphFont = new Gdiplus::Font(g_pGlyphFamily, 11.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pTooltipGlyphFont = new Gdiplus::Font(g_pGlyphFamily, 9.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pFooterGlyphFont = new Gdiplus::Font(g_pGlyphFamily, 13.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        g_pFooterLabelFont = new Gdiplus::Font(g_pFontText, 8.6f, Gdiplus::FontStyleBold, Gdiplus::UnitPoint);
    }

    static void FreeFonts() {
        delete g_pTitleFont;
        delete g_pTabActiveFont;
        delete g_pTabInactiveFont;
        delete g_pAllAppsFont;
        delete g_pTileFont;
        delete g_pHintFont;
        delete g_pMenuFont;
        delete g_pTooltipFont;
        delete g_pTooltipBoldFont;
        delete g_pGlyphFont;
        delete g_pTooltipGlyphFont;
        delete g_pFooterGlyphFont;
        delete g_pFooterLabelFont;

        delete g_pFontDisplay;
        delete g_pFontText;
        delete g_pFontSmall;
        delete g_pGlyphFamily;
    }

    static void AddRoundedRectToPath(Gdiplus::GraphicsPath& path, Gdiplus::RectF rect, float radius) {
        float d = radius * 2.0f;
        path.AddArc(rect.X, rect.Y, d, d, 180.0f, 90.0f);
        path.AddArc(rect.X + rect.Width - d, rect.Y, d, d, 270.0f, 90.0f);
        path.AddArc(rect.X + rect.Width - d, rect.Y + rect.Height - d, d, d, 0.0f, 90.0f);
        path.AddArc(rect.X, rect.Y + rect.Height - d, d, d, 90.0f, 90.0f);
        path.CloseFigure();
    }

    static Gdiplus::Color GetThemeBgColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(255, 27, 27, 27) : Gdiplus::Color(255, 246, 246, 248);
    }
    static Gdiplus::Color GetSearchBgColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(255, 34, 34, 34) : Gdiplus::Color(255, 255, 255, 255);
    }
    static Gdiplus::Color GetCardBgColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(255, 36, 36, 36) : Gdiplus::Color(255, 255, 255, 255);
    }
    static Gdiplus::Color GetTextPrimaryColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 20, 20, 20);
    }
    static Gdiplus::Color GetTextSecondaryColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(255, 145, 145, 145) : Gdiplus::Color(255, 115, 115, 120);
    }
    static Gdiplus::Color GetHoverColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(18, 255, 255, 255) : Gdiplus::Color(14, 0, 0, 0);
    }
    static Gdiplus::Color GetBorderColor() {
        return Config::IsDarkMode() ? Gdiplus::Color(25, 255, 255, 255) : Gdiplus::Color(20, 0, 0, 0);
    }

    static void DrawBackground(Gdiplus::Graphics& g, const RECT& rc) {
        Gdiplus::SolidBrush bgBrush(GetThemeBgColor());
        g.FillRectangle(&bgBrush, 0, 0, rc.right, rc.bottom);
    }

    static void DrawSearchBar(Gdiplus::Graphics& g, const RECT& rc, bool hasSearchText, bool editHasFocus) {
        float padX = 52.0f;
        float padY = 20.0f;
        float h = 34.0f;
        Gdiplus::RectF searchRect(padX, padY, (float)rc.right - padX * 2.0f, h);
        Gdiplus::GraphicsPath searchPath;
        AddRoundedRectToPath(searchPath, searchRect, 7.0f);

        Gdiplus::SolidBrush searchBg(GetSearchBgColor());
        g.FillPath(&searchBg, &searchPath);

        Gdiplus::Color borderCol = editHasFocus
            ? (Config::IsDarkMode() ? Gdiplus::Color(160, 96, 175, 255) : Gdiplus::Color(160, 0, 103, 192))
            : (Config::IsDarkMode() ? Gdiplus::Color(28, 255, 255, 255) : Gdiplus::Color(20, 0, 0, 0));

        Gdiplus::Pen searchPen(borderCol, 1.0f);
        g.DrawPath(&searchPen, &searchPath);

        float magD = 12.0f;
        float magX = padX + 13.0f;
        float magY = searchRect.Y + (searchRect.Height - magD) / 2.0f;

        Gdiplus::Color magColor = editHasFocus
            ? (Config::IsDarkMode() ? Gdiplus::Color(255, 96, 175, 255) : Gdiplus::Color(255, 0, 103, 192))
            : GetTextSecondaryColor();

        Gdiplus::Pen magPen(magColor, 1.6f);
        magPen.SetStartCap(Gdiplus::LineCapRound);
        magPen.SetEndCap(Gdiplus::LineCapRound);

        g.DrawEllipse(&magPen, magX, magY, magD, magD);

        float r = magD / 2.0f;
        float cx = magX + r;
        float cy = magY + r;
        float startX = cx + r * 0.7071f;
        float startY = cy + r * 0.7071f;
        float handleLen = 4.0f;
        g.DrawLine(&magPen, startX, startY, startX + handleLen, startY + handleLen);
    }

    static void DrawSubHeader(Gdiplus::Graphics& g, const RECT& rc,
                              std::vector<TabDefinition>& tabs, int activeIndex,
                              int tabScrollX, int maxTabScrollX, bool hasTabOverflow,
                              int tabClipLeft, int tabClipRight,
                              const RECT& scrollLeftRect, bool scrollLeftHovered,
                              const RECT& scrollRightRect, bool scrollRightHovered,
                              const RECT& addTabRect, bool addTabHovered,
                              const RECT& toggleRect, bool isAllAppsMode, bool toggleHov) {

        Gdiplus::StringFormat centerFormat;
        centerFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        centerFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        centerFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        centerFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

        if (hasTabOverflow && scrollLeftRect.right > scrollLeftRect.left) {
            bool canScrollLeft = (tabScrollX > 0);
            Gdiplus::RectF leftF((float)scrollLeftRect.left, (float)scrollLeftRect.top, (float)(scrollLeftRect.right - scrollLeftRect.left), (float)(scrollLeftRect.bottom - scrollLeftRect.top));
            leftF.Inflate(-2.0f, -3.0f);
            if (scrollLeftHovered && canScrollLeft) {
                Gdiplus::GraphicsPath p;
                AddRoundedRectToPath(p, leftF, 6.0f);
                Gdiplus::SolidBrush hovB(GetHoverColor());
                g.FillPath(&hovB, &p);
            }
            Gdiplus::SolidBrush arrBrush(canScrollLeft ? (scrollLeftHovered ? GetTextPrimaryColor() : GetTextSecondaryColor()) : Gdiplus::Color(60, 128, 128, 128));
            g.DrawString(L"\xE76B", -1, g_pGlyphFont, leftF, &centerFormat, &arrBrush);
        }

        if (hasTabOverflow && scrollRightRect.right > scrollRightRect.left) {
            bool canScrollRight = (tabScrollX < maxTabScrollX);
            Gdiplus::RectF rightF((float)scrollRightRect.left, (float)scrollRightRect.top, (float)(scrollRightRect.right - scrollRightRect.left), (float)(scrollRightRect.bottom - scrollRightRect.top));
            rightF.Inflate(-2.0f, -3.0f);
            if (scrollRightHovered && canScrollRight) {
                Gdiplus::GraphicsPath p;
                AddRoundedRectToPath(p, rightF, 6.0f);
                Gdiplus::SolidBrush hovB(GetHoverColor());
                g.FillPath(&hovB, &p);
            }
            Gdiplus::SolidBrush arrBrush(canScrollRight ? (scrollRightHovered ? GetTextPrimaryColor() : GetTextSecondaryColor()) : Gdiplus::Color(60, 128, 128, 128));
            g.DrawString(L"\xE76C", -1, g_pGlyphFont, rightF, &centerFormat, &arrBrush);
        }

        for (size_t i = 0; i < tabs.size(); ++i) {
            if (!tabs[i].visible) continue;

            bool active = (!isAllAppsMode && (int)i == activeIndex);
            bool hovered = tabs[i].hovered;

            Gdiplus::RectF rectF((float)tabs[i].rect.left, (float)tabs[i].rect.top,
                                (float)(tabs[i].rect.right - tabs[i].rect.left),
                                (float)(tabs[i].rect.bottom - tabs[i].rect.top));

            if (rectF.X + rectF.Width < (float)tabClipLeft || rectF.X > (float)tabClipRight) continue;

            Gdiplus::RectF pillRect = rectF;
            pillRect.Inflate(-2.0f, -3.0f);

            if (hovered) {
                Gdiplus::GraphicsPath pill;
                AddRoundedRectToPath(pill, pillRect, 6.0f);
                Gdiplus::SolidBrush hovBrush(GetHoverColor());
                g.FillPath(&hovBrush, &pill);
            }

            std::wstring label = Config::GetTabDisplayName(tabs[i]);

            Gdiplus::Color textColor;
            if (active) {
                textColor = Config::IsDarkMode() ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 20, 20, 20);
            } else if (hovered) {
                textColor = Config::IsDarkMode() ? Gdiplus::Color(255, 225, 225, 225) : Gdiplus::Color(255, 35, 35, 35);
            } else {
                textColor = GetTextSecondaryColor();
            }

            Gdiplus::SolidBrush textBrush(textColor);
            g.DrawString(label.c_str(), -1, active ? g_pTabActiveFont : g_pTabInactiveFont, rectF, &centerFormat, &textBrush);
        }

        if (addTabRect.right > addTabRect.left) {
            Gdiplus::RectF addRectF((float)addTabRect.left, (float)addTabRect.top, (float)(addTabRect.right - addTabRect.left), (float)(addTabRect.bottom - addTabRect.top));
            addRectF.Inflate(-2.0f, -3.0f);
            if (addTabHovered) {
                Gdiplus::GraphicsPath pill;
                AddRoundedRectToPath(pill, addRectF, 6.0f);
                Gdiplus::SolidBrush hovBrush(GetHoverColor());
                g.FillPath(&hovBrush, &pill);
            }
            Gdiplus::SolidBrush addGlyphBrush(addTabHovered ? GetTextPrimaryColor() : GetTextSecondaryColor());
            g.DrawString(L"\xE710", -1, g_pGlyphFont, addRectF, &centerFormat, &addGlyphBrush);
        }

        Gdiplus::RectF togRectF((float)toggleRect.left, (float)toggleRect.top, (float)(toggleRect.right - toggleRect.left), (float)(toggleRect.bottom - toggleRect.top));
        togRectF.Inflate(-2.0f, -3.0f);
        if (toggleHov) {
            Gdiplus::GraphicsPath pill;
            AddRoundedRectToPath(pill, togRectF, 6.0f);
            Gdiplus::SolidBrush hovBrush(GetHoverColor());
            g.FillPath(&hovBrush, &pill);
        }

        const wchar_t* btnText = isAllAppsMode
            ? (Config::IsRussian() ? L"< \x041D\x0430\x0437\x0430\x0434" : L"< Back")
            : (Config::IsRussian() ? L"\x0412\x0441\x0435 \x043F\x0440\x0438\x043B\x043E\x0436\x0435\x043D\x0438\x044F >" : L"All apps >");

        Gdiplus::SolidBrush toggleBtnBrush(toggleHov ? GetTextPrimaryColor() : GetTextSecondaryColor());
        g.DrawString(btnText, -1, g_pAllAppsFont, togRectF, &centerFormat, &toggleBtnBrush);
    }

    static void DrawFooterBar(Gdiplus::Graphics& g, const RECT& rc,
                              const std::vector<Config::FooterButton>& buttons,
                              const std::vector<RECT>& buttonRects,
                              int hoverIndex,
                              bool isSearchMode = false, int searchResultCount = 0,
                              const std::wstring& hoveredItemPath = L"") {
        float footerY = (float)rc.bottom - 52.0f;

        if (!isSearchMode) {
            Gdiplus::Pen divPen(Config::IsDarkMode() ? Gdiplus::Color(20, 255, 255, 255) : Gdiplus::Color(15, 0, 0, 0), 1.0f);
            g.DrawLine(&divPen, 40.0f, footerY, (float)rc.right - 40.0f, footerY);
        }

        if (isSearchMode) {
            Gdiplus::RectF countRect(40.0f, footerY + 1.0f, (float)rc.right - 240.0f, 50.0f);
            Gdiplus::StringFormat leftFmt;
            leftFmt.SetAlignment(Gdiplus::StringAlignmentNear);
            leftFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            leftFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

            Gdiplus::SolidBrush secBrush(GetTextSecondaryColor());
            std::wstring formattedCount = Config::FormatNumberWithSpaces(searchResultCount);
            const wchar_t* prefix = Config::IsRussian() ? L"\x041E\x0431\x044A\x0435\x043A\x0442\x043E\x0432: " : L"Objects: ";
            std::wstring txt = prefix + formattedCount;
            g.DrawString(txt.c_str(), -1, g_pHintFont, countRect, &leftFmt, &secBrush);
        }

        Gdiplus::StringFormat centerFormat;
        centerFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        centerFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::StringFormat labelFormat;
        labelFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        labelFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        labelFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        labelFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

        Gdiplus::Color accentColor = Config::IsDarkMode()
            ? Gdiplus::Color(255, 96, 175, 255)
            : Gdiplus::Color(255, 0, 103, 192);

        for (size_t i = 0; i < buttons.size(); ++i) {
            if (!buttons[i].visible || i >= buttonRects.size()) continue;
            const RECT& r = buttonRects[i];
            if (r.right <= r.left) continue;

            bool hovered = ((int)i == hoverIndex);
            bool accent = buttons[i].accent;

            Gdiplus::RectF btnRect((float)r.left, (float)r.top,
                                   (float)(r.right - r.left), (float)(r.bottom - r.top));

            if (accent || hovered) {
                Gdiplus::GraphicsPath path;
                AddRoundedRectToPath(path, btnRect, 7.0f);

                Gdiplus::Color fillColor;
                if (accent) {
                    fillColor = Config::IsDarkMode()
                        ? (hovered ? Gdiplus::Color(80, 96, 175, 255) : Gdiplus::Color(40, 96, 175, 255))
                        : (hovered ? Gdiplus::Color(58, 0, 103, 192) : Gdiplus::Color(28, 0, 103, 192));
                } else {
                    fillColor = GetHoverColor();
                }
                Gdiplus::SolidBrush fillBrush(fillColor);
                g.FillPath(&fillBrush, &path);
            }

            Gdiplus::SolidBrush textBrush(accent ? accentColor : (hovered ? GetTextPrimaryColor() : GetTextSecondaryColor()));

            std::wstring glyph = Config::GetFooterButtonGlyph(buttons[i]);
            if (!glyph.empty()) {
                g.DrawString(glyph.c_str(), -1, g_pFooterGlyphFont, btnRect, &centerFormat, &textBrush);
            } else {
                std::wstring label = Config::GetFooterButtonLabel(buttons[i]);
                g.DrawString(label.c_str(), -1, g_pFooterLabelFont, btnRect, &labelFormat, &textBrush);
            }
        }
    }

    static void DrawPowerFlyoutUpward(Gdiplus::Graphics& g, const RECT& flyoutRect, int hoverIndex) {
        Gdiplus::RectF flyoutRectF((float)flyoutRect.left, (float)flyoutRect.top, (float)(flyoutRect.right - flyoutRect.left), (float)(flyoutRect.bottom - flyoutRect.top));

        for (int s = 3; s >= 1; --s) {
            Gdiplus::GraphicsPath shadowPath;
            Gdiplus::RectF shadowRectF = flyoutRectF;
            shadowRectF.Offset(0.0f, (float)s * 1.5f);
            shadowRectF.Inflate((float)s * 1.2f, (float)s * 1.2f);
            AddRoundedRectToPath(shadowPath, shadowRectF, 10.0f + (float)s * 1.5f);
            Gdiplus::SolidBrush shadowBrush(Config::IsDarkMode() ? Gdiplus::Color(28, 0, 0, 0) : Gdiplus::Color(16, 0, 0, 0));
            g.FillPath(&shadowBrush, &shadowPath);
        }

        Gdiplus::GraphicsPath cardPath;
        AddRoundedRectToPath(cardPath, flyoutRectF, 10.0f);
        Gdiplus::SolidBrush cardBg(GetCardBgColor());
        Gdiplus::Pen cardBorder(GetBorderColor(), 1.0f);
        g.FillPath(&cardBg, &cardPath);
        g.DrawPath(&cardBorder, &cardPath);

        struct PowerItem {
            const wchar_t* glyph;
            const wchar_t* textRu;
            const wchar_t* textEn;
        };

        const PowerItem items[] = {
            { L"\xE72E", L"\x0411\x043B\x043E\x043A\x0438\x0440\x043E\x0432\x043A\x0430", L"Lock" },
            { L"\xE708", L"\x0421\x043F\x044F\x0449\x0438\x0439 \x0440\x0435\x0436\x0438\x043C", L"Sleep" },
            { L"\xE7E8", L"\x0417\x0430\x0432\x0435\x0440\x0448\x0435\x043D\x0438\x0435 \x0440\x0430\x0431\x043E\x0442\x044B", L"Shut down" },
            { L"\xE777", L"\x041F\x0435\x0440\x0435\x0437\x0430\x0433\x0440\x0435\x0437\x043A\x0430", L"Restart" }
        };

        float itemH = 38.0f;
        float startY = flyoutRectF.Y + 6.0f;

        Gdiplus::StringFormat glyphFormat;
        glyphFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        glyphFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::StringFormat textFormat;
        textFormat.SetAlignment(Gdiplus::StringAlignmentNear);
        textFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::SolidBrush textBrush(GetTextPrimaryColor());

        for (int i = 0; i < 4; ++i) {
            Gdiplus::RectF itemRect(flyoutRectF.X + 6.0f, startY + (i * itemH), flyoutRectF.Width - 12.0f, itemH);

            if (i == hoverIndex) {
                Gdiplus::GraphicsPath hoverPill;
                AddRoundedRectToPath(hoverPill, itemRect, 6.0f);
                Gdiplus::SolidBrush hoverBrush(GetHoverColor());
                g.FillPath(&hoverBrush, &hoverPill);
            }

            Gdiplus::RectF iconRect(itemRect.X + 6.0f, itemRect.Y, 24.0f, itemRect.Height);
            g.DrawString(items[i].glyph, -1, g_pGlyphFont, iconRect, &glyphFormat, &textBrush);

            const wchar_t* txt = Config::IsRussian() ? items[i].textRu : items[i].textEn;
            Gdiplus::RectF labelRect(itemRect.X + 36.0f, itemRect.Y, itemRect.Width - 40.0f, itemRect.Height);
            g.DrawString(txt, -1, g_pMenuFont, labelRect, &textFormat, &textBrush);
        }
    }

    static void DrawFooterTooltip(Gdiplus::Graphics& g, const RECT& windowRc, const RECT& anchor,
                                  const std::wstring& title, const std::wstring& description) {
        const float maxTextW = 300.0f;
        const float padX = 14.0f;
        const float padY = 10.0f;

        Gdiplus::StringFormat wrapFormat;
        wrapFormat.SetAlignment(Gdiplus::StringAlignmentNear);
        wrapFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);

        Gdiplus::RectF measureRect(0.0f, 0.0f, maxTextW, 1000.0f);
        Gdiplus::RectF titleBounds(0, 0, 0, 0);
        Gdiplus::RectF descBounds(0, 0, 0, 0);

        g.MeasureString(title.c_str(), -1, g_pTooltipBoldFont, measureRect, &wrapFormat, &titleBounds);
        g.MeasureString(description.c_str(), -1, g_pTooltipFont, measureRect, &wrapFormat, &descBounds);

        float contentW = (std::max)(titleBounds.Width, descBounds.Width);
        float cardW = (std::max)(200.0f, contentW + padX * 2.0f);
        cardW = (std::min)(cardW, maxTextW + padX * 2.0f);
        float cardH = padY * 2.0f + titleBounds.Height + 6.0f + descBounds.Height;

        float cardX = (float)anchor.right - cardW;
        cardX = (std::max)(24.0f, (std::min)((float)windowRc.right - 24.0f - cardW, cardX));
        float cardY = (float)anchor.top - cardH - 10.0f;

        Gdiplus::RectF cardRect(cardX, cardY, cardW, cardH);

        for (int s = 3; s >= 1; --s) {
            Gdiplus::GraphicsPath shadowPath;
            Gdiplus::RectF shadowRectF = cardRect;
            shadowRectF.Offset(0.0f, (float)s * 1.5f);
            shadowRectF.Inflate((float)s * 1.2f, (float)s * 1.2f);
            AddRoundedRectToPath(shadowPath, shadowRectF, 8.0f + (float)s * 1.5f);
            Gdiplus::SolidBrush shadowBrush(Config::IsDarkMode() ? Gdiplus::Color(28, 0, 0, 0) : Gdiplus::Color(16, 0, 0, 0));
            g.FillPath(&shadowBrush, &shadowPath);
        }

        Gdiplus::GraphicsPath cardPath;
        AddRoundedRectToPath(cardPath, cardRect, 8.0f);
        Gdiplus::SolidBrush cardBg(GetCardBgColor());
        Gdiplus::Pen cardBorder(GetBorderColor(), 1.0f);
        g.FillPath(&cardBg, &cardPath);
        g.DrawPath(&cardBorder, &cardPath);

        Gdiplus::SolidBrush titleBrush(GetTextPrimaryColor());
        Gdiplus::SolidBrush descBrush(GetTextSecondaryColor());

        Gdiplus::RectF titleRect(cardX + padX, cardY + padY, cardW - padX * 2.0f, titleBounds.Height);
        Gdiplus::RectF descRect(cardX + padX, titleRect.Y + titleBounds.Height + 6.0f, cardW - padX * 2.0f, descBounds.Height);

        g.DrawString(title.c_str(), -1, g_pTooltipBoldFont, titleRect, &wrapFormat, &titleBrush);
        g.DrawString(description.c_str(), -1, g_pTooltipFont, descRect, &wrapFormat, &descBrush);
    }

    static void DrawEmptyCard(Gdiplus::Graphics& g, const RECT& rc) {
        Gdiplus::RectF emptyCard(48.0f, 170.0f, (float)rc.right - 96.0f, 180.0f);
        Gdiplus::GraphicsPath emptyPath;
        AddRoundedRectToPath(emptyPath, emptyCard, 12.0f);

        Gdiplus::SolidBrush cardBg(GetCardBgColor());
        Gdiplus::Pen cardBorder(GetBorderColor(), 1.0f);
        g.FillPath(&cardBg, &emptyPath);
        g.DrawPath(&cardBorder, &emptyPath);

        Gdiplus::StringFormat centerFormat;
        centerFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        centerFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::RectF iconRect(emptyCard.X, emptyCard.Y + 28, emptyCard.Width, 24);
        Gdiplus::SolidBrush iconBrush(GetTextSecondaryColor());
        g.DrawString(L"\xE721", -1, g_pFooterGlyphFont, iconRect, &centerFormat, &iconBrush);

        Gdiplus::SolidBrush primaryBrush(GetTextPrimaryColor());
        Gdiplus::RectF label1(emptyCard.X, emptyCard.Y + 60, emptyCard.Width, 26);
        Gdiplus::RectF label2(emptyCard.X, emptyCard.Y + 92, emptyCard.Width, 40);

        const wchar_t* title = Config::IsRussian() ? L"\x042D\x043B\x0435\x043C\x0435\x043D\x0442\x044B \x043D\x0435 \x043D\x0430\x0439\x0434\x0435\x043D\x044B" : L"No items found";
        const wchar_t* hint = Config::IsRussian()
            ? L"\x041D\x0430\x0436\x043C\x0438\x0442\x0435 \x043F\x0440\x0430\x0432\x043E\x0439 \x043A\x043D\x043E\x043F\x043A\x043E\x0439 \x043C\x044B\x0448\x0438, \x0447\x0442\x043E\x0431\x044B \x0437\x0430\x043A\x0440\x0435\x043F\x0438\x0442\x044C \x044D\x043B\x0435\x043C\x0435\x043D\x0442\x044B"
            : L"Right-click anywhere to pin items or create custom tabs";

        g.DrawString(title, -1, g_pTitleFont, label1, &centerFormat, &primaryBrush);
        Gdiplus::SolidBrush hintBrush(GetTextSecondaryColor());
        g.DrawString(hint, -1, g_pHintFont, label2, &centerFormat, &hintBrush);
    }

    static void DrawGrid(Gdiplus::Graphics& g, HDC memDC, const RECT& rc,
                         const std::vector<AppItem>& items,
                         int gridStartX, int gridStartY, int gridCols, int cellWidth, int cellHeight,
                         int viewportHeight, int scrollY, int hoveredIndex,
                         bool isDragging, int dragItemIndex, int dragTargetIndex,
                         int justLaunchedIdx, DWORD justLaunchedTime) {

        int savedDC = SaveDC(memDC);
        HRGN hGdiClipRgn = CreateRectRgn(gridStartX - 4, gridStartY, rc.right - 16, gridStartY + viewportHeight);
        SelectClipRgn(memDC, hGdiClipRgn);
        DeleteObject(hGdiClipRgn);

        Gdiplus::RectF clipRectF((float)gridStartX - 4.0f, (float)gridStartY, (float)(rc.right - 16 - (gridStartX - 4)), (float)viewportHeight);
        g.SetClip(clipRectF);

        Gdiplus::StringFormat tileFormat;
        tileFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        tileFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
        tileFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        tileFormat.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);

        DWORD now = GetTickCount();

        for (size_t i = 0; i < items.size(); ++i) {
            int col = (int)i % gridCols;
            int row = (int)i / gridCols;

            int tileLeft = gridStartX + (col * cellWidth);
            int tileTop = gridStartY + (row * cellHeight) - scrollY;
            int tileBottom = tileTop + cellHeight;

            if (tileBottom < gridStartY - 5 || tileTop > gridStartY + viewportHeight + 5) continue;

            Gdiplus::RectF tileRect((float)tileLeft + 2.0f, (float)tileTop + 2.0f, (float)cellWidth - 4.0f, (float)cellHeight - 4.0f);

            if (isDragging && (int)i == dragItemIndex) {
                Gdiplus::GraphicsPath slotPath;
                AddRoundedRectToPath(slotPath, tileRect, 9.0f);
                Gdiplus::Pen slotPen(GetTextSecondaryColor(), 1.5f);
                slotPen.SetDashStyle(Gdiplus::DashStyleDash);
                g.DrawPath(&slotPen, &slotPath);
                continue;
            }

            if (isDragging && (int)i == dragTargetIndex) {
                Gdiplus::GraphicsPath targetGlow;
                AddRoundedRectToPath(targetGlow, tileRect, 9.0f);
                Gdiplus::SolidBrush glowBrush(Gdiplus::Color(60, 100, 160, 255));
                Gdiplus::Pen glowPen(Gdiplus::Color(200, 120, 180, 255), 1.5f);
                g.FillPath(&glowBrush, &targetGlow);
                g.DrawPath(&glowPen, &targetGlow);
            } else if ((int)i == justLaunchedIdx && (now - justLaunchedTime < 500)) {
                Gdiplus::GraphicsPath launchPath;
                AddRoundedRectToPath(launchPath, tileRect, 9.0f);
                Gdiplus::SolidBrush flashBg(Gdiplus::Color(65, 0, 120, 215));
                Gdiplus::Pen flashPen(Gdiplus::Color(180, 0, 140, 255), 1.2f);
                g.FillPath(&flashBg, &launchPath);
                g.DrawPath(&flashPen, &launchPath);
            } else if ((int)i == hoveredIndex && !isDragging) {
                Gdiplus::GraphicsPath tilePath;
                AddRoundedRectToPath(tilePath, tileRect, 8.0f);

                if (Config::IsDarkMode()) {
                    Gdiplus::LinearGradientBrush hovFill(
                        tileRect,
                        Gdiplus::Color(34, 255, 255, 255),
                        Gdiplus::Color(18, 255, 255, 255),
                        Gdiplus::LinearGradientModeVertical
                    );
                    g.FillPath(&hovFill, &tilePath);

                    Gdiplus::LinearGradientBrush hovBorder(
                        tileRect,
                        Gdiplus::Color(65, 255, 255, 255),
                        Gdiplus::Color(24, 255, 255, 255),
                        Gdiplus::LinearGradientModeVertical
                    );
                    Gdiplus::Pen borderPen(&hovBorder, 1.0f);
                    g.DrawPath(&borderPen, &tilePath);
                } else {
                    Gdiplus::SolidBrush hovFill(Gdiplus::Color(255, 255, 255, 255));
                    g.FillPath(&hovFill, &tilePath);

                    Gdiplus::Pen borderPen(Gdiplus::Color(25, 0, 0, 0), 1.0f);
                    g.DrawPath(&borderPen, &tilePath);
                }
            }

            if (items[i].hIcon) {
                int iconX = tileLeft + (cellWidth - 32) / 2;
                int iconY = tileTop + 8;
                DrawIconEx(memDC, iconX, iconY, items[i].hIcon, 32, 32, 0, (HBRUSH)NULL, DI_NORMAL);
            }

            bool isItemHovered = ((int)i == hoveredIndex && !isDragging);
            Gdiplus::Color labelColor = (isItemHovered && Config::IsDarkMode())
                ? Gdiplus::Color(255, 255, 255, 255)
                : GetTextPrimaryColor();

            Gdiplus::RectF labelRect((float)tileLeft + 4.0f, (float)tileTop + 44.0f, (float)cellWidth - 8.0f, 38.0f);
            Gdiplus::SolidBrush labelBrush(labelColor);
            g.DrawString(items[i].name.c_str(), -1, g_pTileFont, labelRect, &tileFormat, &labelBrush);
        }

        g.ResetClip();
        RestoreDC(memDC, savedDC);
    }

    static void DrawSearchTableHeader(Gdiplus::Graphics& g, const RECT& rc) {
        Gdiplus::RectF hdrRect(32.0f, 66.0f, 676.0f, 28.0f);
        Gdiplus::GraphicsPath hdrPath;
        AddRoundedRectToPath(hdrPath, hdrRect, 6.0f);
        Gdiplus::SolidBrush hdrBg(Config::IsDarkMode() ? Gdiplus::Color(14, 255, 255, 255) : Gdiplus::Color(14, 0, 0, 0));
        g.FillPath(&hdrBg, &hdrPath);

        Gdiplus::StringFormat hdrFmt;
        hdrFmt.SetAlignment(Gdiplus::StringAlignmentNear);
        hdrFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        hdrFmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        hdrFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        Gdiplus::SolidBrush hdrBrush(GetTextSecondaryColor());
        Gdiplus::Pen sepPen(GetBorderColor(), 1.0f);

        const wchar_t* colName = Config::IsRussian() ? L"\x0418\x043C\x044F" : L"Name";
        const wchar_t* colPath = Config::IsRussian() ? L"\x041F\x0443\x0442\x044C" : L"Path";
        const wchar_t* colSize = Config::IsRussian() ? L"\x0420\x0430\x0437\x043C\x0435\x0440" : L"Size";
        const wchar_t* colDate = Config::IsRussian() ? L"\x0414\x0430\x0442\x0430" : L"Date";

        Gdiplus::RectF nameHdr(42.0f, 66.0f, 172.0f, 28.0f);
        g.DrawString(colName, -1, g_pTooltipBoldFont, nameHdr, &hdrFmt, &hdrBrush);
        g.DrawLine(&sepPen, 218.0f, 72.0f, 218.0f, 88.0f);

        Gdiplus::RectF pathHdr(226.0f, 66.0f, 278.0f, 28.0f);
        g.DrawString(colPath, -1, g_pTooltipBoldFont, pathHdr, &hdrFmt, &hdrBrush);
        g.DrawLine(&sepPen, 510.0f, 72.0f, 510.0f, 88.0f);

        Gdiplus::RectF sizeHdr(518.0f, 66.0f, 66.0f, 28.0f);
        g.DrawString(colSize, -1, g_pTooltipBoldFont, sizeHdr, &hdrFmt, &hdrBrush);
        g.DrawLine(&sepPen, 590.0f, 72.0f, 590.0f, 88.0f);

        Gdiplus::RectF dateHdr(598.0f, 66.0f, 88.0f, 28.0f);
        g.DrawString(colDate, -1, g_pTooltipBoldFont, dateHdr, &hdrFmt, &hdrBrush);
    }

    template <typename RowProviderFunc>
    static void DrawTableList(Gdiplus::Graphics& g, HDC memDC, const RECT& rc,
                              int totalCount,
                              RowProviderFunc&& getRowInfo,
                              int startX, int startY, int rowHeight, int viewportHeight,
                              int scrollY, int hoveredIndex,
                              int justLaunchedIdx, DWORD justLaunchedTime) {
        int savedDC = SaveDC(memDC);
        HRGN hGdiClipRgn = CreateRectRgn(startX - 2, startY, startX + 680, startY + viewportHeight);
        SelectClipRgn(memDC, hGdiClipRgn);
        DeleteObject(hGdiClipRgn);

        Gdiplus::RectF clipRectF((float)startX - 2.0f, (float)startY, 680.0f, (float)viewportHeight);
        g.SetClip(clipRectF);

        Gdiplus::StringFormat nearFormat;
        nearFormat.SetAlignment(Gdiplus::StringAlignmentNear);
        nearFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        nearFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        nearFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        Gdiplus::StringFormat pathFormat;
        pathFormat.SetAlignment(Gdiplus::StringAlignmentNear);
        pathFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        pathFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisPath);
        pathFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        Gdiplus::SolidBrush primaryBrush(GetTextPrimaryColor());
        Gdiplus::SolidBrush secondaryBrush(GetTextSecondaryColor());
        Gdiplus::Color sepCol = Config::IsDarkMode() ? Gdiplus::Color(10, 255, 255, 255) : Gdiplus::Color(10, 0, 0, 0);
        Gdiplus::Pen sepPen(sepCol, 1.0f);

        DWORD now = GetTickCount();

        int firstVisible = (std::max)(0, (scrollY - 4) / rowHeight);
        int lastVisible = (std::min)(totalCount - 1, (scrollY + viewportHeight + 4) / rowHeight);

        for (int i = firstVisible; i <= lastVisible; ++i) {
            std::wstring name, path, sizeStr, dateStr, target;
            HICON hIcon = nullptr;
            bool isDir = false;
            if (!getRowInfo(i, name, path, sizeStr, dateStr, hIcon, isDir, target)) continue;

            int rowTop = startY + (int)i * rowHeight - scrollY;
            Gdiplus::RectF rowRect((float)startX, (float)rowTop + 1.0f, 676.0f, (float)rowHeight - 2.0f);

            if (i == justLaunchedIdx && (now - justLaunchedTime) < 400) {
                Gdiplus::GraphicsPath rowPath;
                AddRoundedRectToPath(rowPath, rowRect, 5.0f);
                Gdiplus::SolidBrush flashBrush(Gdiplus::Color(60, 0, 120, 215));
                g.FillPath(&flashBrush, &rowPath);
            } else if (i == hoveredIndex) {
                Gdiplus::GraphicsPath rowPath;
                AddRoundedRectToPath(rowPath, rowRect, 5.0f);
                Gdiplus::SolidBrush hovBrush(GetHoverColor());
                g.FillPath(&hovBrush, &rowPath);
            }

            int iconSize = 18;
            int iconY = rowTop + (rowHeight - iconSize) / 2;
            if (hIcon) {
                DrawIconEx(memDC, startX + 6, iconY, hIcon, iconSize, iconSize, 0, (HBRUSH)NULL, DI_NORMAL);
            }

            Gdiplus::RectF nameRect((float)startX + 28.0f, (float)rowTop, 172.0f, (float)rowHeight);
            g.DrawString(name.c_str(), -1, g_pMenuFont, nameRect, &nearFormat, &primaryBrush);

            Gdiplus::RectF pathRect(226.0f, (float)rowTop, 278.0f, (float)rowHeight);
            g.DrawString(path.c_str(), -1, g_pHintFont, pathRect, &pathFormat, &secondaryBrush);

            Gdiplus::RectF sizeRect(518.0f, (float)rowTop, 66.0f, (float)rowHeight);
            g.DrawString(sizeStr.c_str(), -1, g_pHintFont, sizeRect, &nearFormat, &secondaryBrush);

            Gdiplus::RectF dateRect(598.0f, (float)rowTop, 88.0f, (float)rowHeight);
            g.DrawString(dateStr.c_str(), -1, g_pHintFont, dateRect, &nearFormat, &secondaryBrush);

            if (i + 1 < totalCount) {
                g.DrawLine(&sepPen, (float)startX + 4.0f, (float)(rowTop + rowHeight - 1), (float)startX + 672.0f, (float)(rowTop + rowHeight - 1));
            }
        }

        g.ResetClip();
        RestoreDC(memDC, savedDC);
    }

    static void DrawSearchItemTooltip(Gdiplus::Graphics& g,
                                      const std::wstring& name,
                                      const std::wstring& fullPath,
                                      const std::wstring& sizeStr,
                                      const std::wstring& dateStr,
                                      bool isDir,
                                      int rowTop, int rowHeight, int menuWidth) {
        if (fullPath.empty()) return;

        Gdiplus::StringFormat singleLineFmt;
        singleLineFmt.SetAlignment(Gdiplus::StringAlignmentNear);
        singleLineFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        singleLineFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        Gdiplus::StringFormat pathFmt;
        pathFmt.SetAlignment(Gdiplus::StringAlignmentNear);
        pathFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        pathFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        pathFmt.SetTrimming(Gdiplus::StringTrimmingEllipsisPath);

        Gdiplus::RectF layoutRect(0.0f, 0.0f, 620.0f, 30.0f);
        Gdiplus::RectF pathBox;
        g.MeasureString(fullPath.c_str(), -1, g_pTooltipFont, layoutRect, &singleLineFmt, &pathBox);

        Gdiplus::RectF nameBox;
        g.MeasureString(name.c_str(), -1, g_pTooltipBoldFont, layoutRect, &singleLineFmt, &nameBox);

        bool hasMeta = (!sizeStr.empty() || !dateStr.empty());
        float contentW = (std::max)(nameBox.Width + 48.0f, pathBox.Width + 48.0f);
        float tipW = (std::min)(660.0f, (std::max)(300.0f, contentW));
        float tipH = hasMeta ? 72.0f : 54.0f;

        float tipX = 40.0f;
        if (tipW < 640.0f) {
            tipX = (std::max)(32.0f, (std::min)((float)menuWidth - tipW - 32.0f, 40.0f));
        }

        float tipY = (float)rowTop + (float)rowHeight + 6.0f;
        if (rowTop >= 360) {
            tipY = (float)rowTop - tipH - 6.0f;
        }

        Gdiplus::RectF tipRect(tipX, tipY, tipW, tipH);

        for (int s = 4; s >= 1; --s) {
            Gdiplus::GraphicsPath sPath;
            Gdiplus::RectF sRect = tipRect;
            sRect.Offset(0.0f, (float)s * 1.5f);
            sRect.Inflate((float)s * 1.0f, (float)s * 1.0f);
            AddRoundedRectToPath(sPath, sRect, 8.0f + (float)s);
            Gdiplus::SolidBrush sBrush(Config::IsDarkMode() ? Gdiplus::Color(28, 0, 0, 0) : Gdiplus::Color(14, 0, 0, 0));
            g.FillPath(&sBrush, &sPath);
        }

        Gdiplus::GraphicsPath tipPath;
        AddRoundedRectToPath(tipPath, tipRect, 8.0f);
        Gdiplus::Color cardBg = Config::IsDarkMode() ? Gdiplus::Color(255, 34, 34, 36) : Gdiplus::Color(255, 255, 255, 255);
        Gdiplus::Color borderCol = Config::IsDarkMode() ? Gdiplus::Color(200, 72, 72, 76) : Gdiplus::Color(200, 210, 210, 216);
        Gdiplus::SolidBrush bgBrush(cardBg);
        Gdiplus::Pen borderPen(borderCol, 1.0f);
        g.FillPath(&bgBrush, &tipPath);
        g.DrawPath(&borderPen, &tipPath);

        Gdiplus::RectF iconBox(tipX + 10.0f, tipY + 8.0f, 18.0f, 18.0f);
        Gdiplus::StringFormat iconFmt;
        iconFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        iconFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush iconBrush(GetTextSecondaryColor());
        g.DrawString(isDir ? L"\xED25" : L"\xE7C3", -1, g_pTooltipGlyphFont, iconBox, &iconFmt, &iconBrush);

        Gdiplus::RectF nBox(tipX + 32.0f, tipY + 7.0f, tipW - 44.0f, 20.0f);
        Gdiplus::SolidBrush nameBrush(GetTextPrimaryColor());
        g.DrawString(name.c_str(), -1, g_pTooltipBoldFont, nBox, &singleLineFmt, &nameBrush);

        Gdiplus::RectF pBox(tipX + 32.0f, tipY + 28.0f, tipW - 44.0f, 18.0f);
        Gdiplus::SolidBrush pathBrush(GetTextSecondaryColor());
        g.DrawString(fullPath.c_str(), -1, g_pTooltipFont, pBox, &pathFmt, &pathBrush);

        if (hasMeta) {
            std::wstring meta;
            if (!sizeStr.empty()) meta += sizeStr;
            if (!sizeStr.empty() && !dateStr.empty()) meta += L"   \x2022   ";
            if (!dateStr.empty()) meta += dateStr;

            Gdiplus::RectF metaRect(tipX + 32.0f, tipY + 48.0f, tipW - 44.0f, 18.0f);
            Gdiplus::SolidBrush metaBrush(GetTextSecondaryColor());
            g.DrawString(meta.c_str(), -1, g_pHintFont, metaRect, &singleLineFmt, &metaBrush);
        }
    }

    static void DrawScrollBar(Gdiplus::Graphics& g, const RECT& rc, int gridStartY, int viewportHeight, int scrollY, int maxScrollY, bool isHovered = false, bool isDragging = false) {
        if (maxScrollY <= 0) return;

        float scrollTrackHeight = (float)viewportHeight;
        float thumbHeight = (std::max)(32.0f, scrollTrackHeight * scrollTrackHeight / (scrollTrackHeight + (float)maxScrollY));
        float thumbY = (float)gridStartY + ((float)scrollY / (float)maxScrollY) * (scrollTrackHeight - thumbHeight);

        bool active = (isHovered || isDragging);
        float thumbWidth = active ? 8.0f : 4.0f;
        float thumbX = active ? ((float)rc.right - 16.0f) : ((float)rc.right - 14.0f);
        float cornerRadius = active ? 4.0f : 2.0f;

        Gdiplus::RectF scrollThumbRect(thumbX, thumbY, thumbWidth, thumbHeight);
        Gdiplus::GraphicsPath thumbPath;
        AddRoundedRectToPath(thumbPath, scrollThumbRect, cornerRadius);

        int alpha = isDragging ? 180 : (isHovered ? 130 : 70);
        Gdiplus::Color thumbColor = Config::IsDarkMode() ? Gdiplus::Color(alpha, 255, 255, 255) : Gdiplus::Color(alpha, 0, 0, 0);
        Gdiplus::SolidBrush thumbBrush(thumbColor);
        g.FillPath(&thumbBrush, &thumbPath);
    }

    static void DrawFloatingDragItem(Gdiplus::Graphics& g, HDC memDC, const AppItem& item, POINT currentPt, int cellWidth, int cellHeight) {
        float dragX = (float)currentPt.x - cellWidth / 2.0f;
        float dragY = (float)currentPt.y - 24.0f;
        Gdiplus::RectF dragRect(dragX, dragY, (float)cellWidth, (float)cellHeight);

        Gdiplus::GraphicsPath dragCard;
        AddRoundedRectToPath(dragCard, dragRect, 9.0f);
        Gdiplus::Color cardColor = Config::IsDarkMode() ? Gdiplus::Color(230, 48, 48, 48) : Gdiplus::Color(230, 255, 255, 255);
        Gdiplus::SolidBrush dragCardBrush(cardColor);
        Gdiplus::Pen dragCardPen(Gdiplus::Color(255, 0, 120, 215), 1.5f);
        g.FillPath(&dragCardBrush, &dragCard);
        g.DrawPath(&dragCardPen, &dragCard);

        if (item.hIcon) {
            int iconX = (int)dragX + (cellWidth - 32) / 2;
            int iconY = (int)dragY + 8;
            DrawIconEx(memDC, iconX, iconY, item.hIcon, 32, 32, 0, (HBRUSH)NULL, DI_NORMAL);
        }

        Gdiplus::StringFormat tileFormat;
        tileFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
        tileFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
        tileFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        tileFormat.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);

        Gdiplus::RectF dragLabelRect(dragX + 4.0f, dragY + 44.0f, (float)cellWidth - 8.0f, 38.0f);
        Gdiplus::SolidBrush textBrush(GetTextPrimaryColor());
        g.DrawString(item.name.c_str(), -1, g_pTileFont, dragLabelRect, &tileFormat, &textBrush);
    }

    static std::wstring ResolveItemContainingDirectory(const AppItem& item) {
        if (item.isDirectory) return item.target;
        std::wstring path = AppIndexer::ResolveItemRealTargetPath(item);
        size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            return path.substr(0, slash);
        }
        return path;
    }

    static void DrawItemPathTooltip(Gdiplus::Graphics& g, const AppItem& item, int tileX, int tileY, int cellWidth, int cellHeight, int menuWidth, int menuHeight = 0) {
        std::wstring realPath = AppIndexer::ResolveItemRealTargetPath(item);
        if (realPath.empty()) {
            realPath = item.target;
        }
        if (realPath.empty()) return;

        bool isDir = item.isDirectory;
        DWORD attr = GetFileAttributesW(realPath.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            isDir = true;
        }

        std::wstring displayTarget = realPath;
        if (displayTarget.rfind(L"shell:AppsFolder\\", 0) == 0) {
            displayTarget = Config::IsRussian() ? L"\x041F\x0440\x0438\x043B\x043E\x0436\x0435\x043D\x0438\x0435" : L"Application";
        }

        std::wstring sizeStr = item.sizeStr;
        std::wstring dateStr = item.dateStr;

        if ((sizeStr.empty() && !isDir) || dateStr.empty()) {
            WIN32_FILE_ATTRIBUTE_DATA fad;
            const wchar_t* queryTarget = (attr != INVALID_FILE_ATTRIBUTES) ? realPath.c_str() : item.target.c_str();
            if (GetFileAttributesExW(queryTarget, GetFileExInfoStandard, &fad)) {
                if (!isDir && sizeStr.empty()) {
                    ULARGE_INTEGER ul;
                    ul.LowPart = fad.nFileSizeLow;
                    ul.HighPart = fad.nFileSizeHigh;
                    uint64_t bytes = ul.QuadPart;

                    wchar_t szBuf[32];
                    if (bytes < 1024) {
                        swprintf_s(szBuf, Config::IsRussian() ? L"%llu \x0411" : L"%llu B", bytes);
                    } else if (bytes < 1024 * 1024) {
                        uint64_t kb = (bytes + 1023) / 1024;
                        swprintf_s(szBuf, Config::IsRussian() ? L"%llu \x041A\x0411" : L"%llu KB", kb);
                    } else if (bytes < 1024ULL * 1024 * 1024) {
                        double mb = (double)bytes / (1024.0 * 1024.0);
                        swprintf_s(szBuf, Config::IsRussian() ? L"%.1f \x041C\x0411" : L"%.1f MB", mb);
                    } else {
                        double gb = (double)bytes / (1024.0 * 1024.0 * 1024.0);
                        swprintf_s(szBuf, Config::IsRussian() ? L"%.2f \x0413\x0411" : L"%.2f GB", gb);
                    }
                    sizeStr = szBuf;
                }

                if (dateStr.empty()) {
                    FILETIME localFt;
                    if (FileTimeToLocalFileTime(&fad.ftLastWriteTime, &localFt)) {
                        SYSTEMTIME st;
                        if (FileTimeToSystemTime(&localFt, &st)) {
                            wchar_t dtBuf[32];
                            swprintf_s(dtBuf, L"%02d.%02d.%04d %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
                            dateStr = dtBuf;
                        }
                    }
                }
            }
        }

        std::wstring meta;
        if (!sizeStr.empty()) meta += sizeStr;
        if (!sizeStr.empty() && !dateStr.empty()) meta += L"   \x2022   ";
        if (!dateStr.empty()) meta += dateStr;
        bool hasMeta = !meta.empty();

        Gdiplus::StringFormat singleLineFmt;
        singleLineFmt.SetAlignment(Gdiplus::StringAlignmentNear);
        singleLineFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        singleLineFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        Gdiplus::StringFormat pathFmt;
        pathFmt.SetAlignment(Gdiplus::StringAlignmentNear);
        pathFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        pathFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        pathFmt.SetTrimming(Gdiplus::StringTrimmingEllipsisPath);

        Gdiplus::RectF layoutRect(0.0f, 0.0f, 620.0f, 30.0f);
        Gdiplus::RectF nameBox;
        g.MeasureString(item.name.c_str(), -1, g_pTooltipBoldFont, layoutRect, &singleLineFmt, &nameBox);

        Gdiplus::RectF pathBox;
        g.MeasureString(displayTarget.c_str(), -1, g_pTooltipFont, layoutRect, &singleLineFmt, &pathBox);

        Gdiplus::RectF metaBox(0.0f, 0.0f, 0.0f, 0.0f);
        if (hasMeta) {
            g.MeasureString(meta.c_str(), -1, g_pHintFont, layoutRect, &singleLineFmt, &metaBox);
        }

        float contentW = (std::max)({ nameBox.Width + 48.0f, pathBox.Width + 48.0f, metaBox.Width + 48.0f });
        float tipW = (std::min)((float)menuWidth - 48.0f, (std::max)(220.0f, contentW));
        float tipH = hasMeta ? 72.0f : 54.0f;

        float tipX = (float)tileX + ((float)cellWidth - tipW) / 2.0f;
        if (tipX < 24.0f) tipX = 24.0f;
        if (tipX + tipW > (float)menuWidth - 24.0f) tipX = (float)menuWidth - 24.0f - tipW;

        float tipY = (float)tileY - tipH - 8.0f;
        if (tipY < 106.0f) {
            tipY = (float)tileY + (float)cellHeight + 8.0f;
        }
        if (menuHeight > 0 && tipY + tipH > (float)menuHeight - 56.0f) {
            if ((float)tileY - tipH - 8.0f >= 106.0f) {
                tipY = (float)tileY - tipH - 8.0f;
            } else {
                tipY = (float)menuHeight - 56.0f - tipH;
            }
        }

        Gdiplus::RectF tipRect(tipX, tipY, tipW, tipH);

        for (int s = 4; s >= 1; --s) {
            Gdiplus::GraphicsPath sPath;
            Gdiplus::RectF sRect = tipRect;
            sRect.Offset(0.0f, (float)s * 1.5f);
            sRect.Inflate((float)s * 1.0f, (float)s * 1.0f);
            AddRoundedRectToPath(sPath, sRect, 8.0f + (float)s);
            Gdiplus::SolidBrush sBrush(Config::IsDarkMode() ? Gdiplus::Color(28, 0, 0, 0) : Gdiplus::Color(14, 0, 0, 0));
            g.FillPath(&sBrush, &sPath);
        }

        Gdiplus::GraphicsPath tipPath;
        AddRoundedRectToPath(tipPath, tipRect, 8.0f);
        Gdiplus::Color cardBg = Config::IsDarkMode() ? Gdiplus::Color(255, 34, 34, 36) : Gdiplus::Color(255, 255, 255, 255);
        Gdiplus::Color borderCol = Config::IsDarkMode() ? Gdiplus::Color(200, 72, 72, 76) : Gdiplus::Color(200, 210, 210, 216);
        Gdiplus::SolidBrush bgBrush(cardBg);
        Gdiplus::Pen borderPen(borderCol, 1.0f);
        g.FillPath(&bgBrush, &tipPath);
        g.DrawPath(&borderPen, &tipPath);

        Gdiplus::RectF iconBox(tipX + 10.0f, tipY + 8.0f, 18.0f, 18.0f);
        Gdiplus::StringFormat iconFmt;
        iconFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        iconFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush iconBrush(GetTextSecondaryColor());
        g.DrawString(isDir ? L"\xED25" : L"\xE7C3", -1, g_pTooltipGlyphFont, iconBox, &iconFmt, &iconBrush);

        Gdiplus::RectF nBox(tipX + 32.0f, tipY + 7.0f, tipW - 44.0f, 20.0f);
        Gdiplus::SolidBrush nameBrush(GetTextPrimaryColor());
        g.DrawString(item.name.c_str(), -1, g_pTooltipBoldFont, nBox, &singleLineFmt, &nameBrush);

        Gdiplus::RectF pBox(tipX + 32.0f, tipY + 28.0f, tipW - 44.0f, 18.0f);
        Gdiplus::SolidBrush pathBrush(GetTextSecondaryColor());
        g.DrawString(displayTarget.c_str(), -1, g_pTooltipFont, pBox, &pathFmt, &pathBrush);

        if (hasMeta) {
            Gdiplus::RectF mBox(tipX + 32.0f, tipY + 48.0f, tipW - 44.0f, 18.0f);
            Gdiplus::SolidBrush metaBrush(GetTextSecondaryColor());
            g.DrawString(meta.c_str(), -1, g_pHintFont, mBox, &singleLineFmt, &metaBrush);
        }
    }
};