#ifndef GUI_THEME_H
#define GUI_THEME_H

#include "imgui.h"
#include <windows.h>
#include <dwmapi.h>

enum AppThemeMode {
    THEME_SYSTEM = 0,
    THEME_DARK   = 1,
    THEME_LIGHT  = 2
};

struct ThemePalette {
    bool   is_dark;
    ImVec4 window_bg;
    ImVec4 card_bg;
    ImVec4 surface_bg;
    ImVec4 surface_hover;
    ImVec4 surface_active;
    ImVec4 border;
    ImVec4 text;
    ImVec4 text_muted;
    ImVec4 accent;
    ImVec4 accent_hover;
    ImVec4 accent_active;
    ImVec4 accent_glow;
    ImVec4 success;
    ImVec4 warn;
    ImVec4 error;
    ImVec4 pill_bg;
};

static inline bool IsSystemDarkTheme()
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return true;
    }

    DWORD value = 0;
    DWORD size = sizeof(value);
    DWORD type = 0;
    LSTATUS res = RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type, (LPBYTE)&value, &size);
    RegCloseKey(hKey);

    if (res == ERROR_SUCCESS && type == REG_DWORD) {
        return value == 0;
    }
    return true;
}

static inline bool ResolveIsDarkTheme(int theme_mode)
{
    if (theme_mode == THEME_DARK)  return true;
    if (theme_mode == THEME_LIGHT) return false;
    return IsSystemDarkTheme();
}

static inline void ApplyWindowTitleBarTheme(HWND hwnd, bool dark)
{
    if (!hwnd)
        return;

    BOOL use_dark = dark ? TRUE : FALSE;
    const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_NEW = 20;
    const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_OLD = 19;

    if (FAILED(DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_NEW, &use_dark, sizeof(use_dark)))) {
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, &use_dark, sizeof(use_dark));
    }
}

static inline ThemePalette GetThemePalette(bool dark)
{
    ThemePalette p = {};
    p.is_dark = dark;

    if (dark) {
        p.window_bg      = ImVec4(0.071f, 0.075f, 0.086f, 1.0f); /* #121316 */
        p.card_bg        = ImVec4(0.106f, 0.114f, 0.133f, 1.0f); /* #1B1D22 */
        p.surface_bg     = ImVec4(0.145f, 0.157f, 0.184f, 1.0f); /* #25282F */
        p.surface_hover  = ImVec4(0.188f, 0.204f, 0.239f, 1.0f); /* #30343D */
        p.surface_active = ImVec4(0.224f, 0.243f, 0.282f, 1.0f); /* #393E48 */
        p.border         = ImVec4(0.176f, 0.192f, 0.227f, 1.0f); /* #2D313A */
        p.text           = ImVec4(0.949f, 0.957f, 0.973f, 1.0f); /* #F2F4F8 */
        p.text_muted     = ImVec4(0.580f, 0.608f, 0.659f, 1.0f); /* #949BA8 */
        p.accent         = ImVec4(0.063f, 0.486f, 0.063f, 1.0f); /* #107C10 */
        p.accent_hover   = ImVec4(0.086f, 0.612f, 0.086f, 1.0f); /* #169C16 */
        p.accent_active  = ImVec4(0.051f, 0.392f, 0.051f, 1.0f); /* #0D640D */
        p.accent_glow    = ImVec4(0.180f, 0.820f, 0.280f, 1.0f); /* #2ED147 */
        p.success        = ImVec4(0.204f, 0.816f, 0.345f, 1.0f); /* #34D058 */
        p.warn           = ImVec4(0.941f, 0.706f, 0.161f, 1.0f); /* #F0B429 */
        p.error          = ImVec4(0.973f, 0.318f, 0.286f, 1.0f); /* #F85149 */
        p.pill_bg        = ImVec4(0.133f, 0.145f, 0.173f, 1.0f); /* #22252C */
    } else {
        p.window_bg      = ImVec4(0.953f, 0.957f, 0.965f, 1.0f); /* #F3F4F6 */
        p.card_bg        = ImVec4(1.000f, 1.000f, 1.000f, 1.0f); /* #FFFFFF */
        p.surface_bg     = ImVec4(0.918f, 0.925f, 0.941f, 1.0f); /* #EAECEF */
        p.surface_hover  = ImVec4(0.867f, 0.878f, 0.902f, 1.0f); /* #DDE0E6 */
        p.surface_active = ImVec4(0.816f, 0.831f, 0.863f, 1.0f); /* #D0D4DC */
        p.border         = ImVec4(0.875f, 0.886f, 0.910f, 1.0f); /* #DFE2E8 */
        p.text           = ImVec4(0.094f, 0.102f, 0.122f, 1.0f); /* #181A1F */
        p.text_muted     = ImVec4(0.369f, 0.396f, 0.451f, 1.0f); /* #5E6573 */
        p.accent         = ImVec4(0.063f, 0.486f, 0.063f, 1.0f); /* #107C10 */
        p.accent_hover   = ImVec4(0.055f, 0.420f, 0.055f, 1.0f); /* #0E6B0E */
        p.accent_active  = ImVec4(0.043f, 0.341f, 0.043f, 1.0f); /* #0B570B */
        p.accent_glow    = ImVec4(0.086f, 0.651f, 0.157f, 1.0f); /* #16A628 */
        p.success        = ImVec4(0.102f, 0.498f, 0.216f, 1.0f); /* #1A7F37 */
        p.warn           = ImVec4(0.604f, 0.404f, 0.000f, 1.0f); /* #9A6700 */
        p.error          = ImVec4(0.812f, 0.133f, 0.180f, 1.0f); /* #CF222E */
        p.pill_bg        = ImVec4(0.910f, 0.918f, 0.933f, 1.0f); /* #E8EAEF */
    }

    return p;
}

static inline ThemePalette ApplyAppTheme(bool dark, float scale = 1.0f)
{
    ThemePalette p = GetThemePalette(dark);
    ImGuiStyle &style = ImGui::GetStyle();
    style = ImGuiStyle();

    style.WindowRounding   = 0.0f;
    style.FrameRounding    = 8.0f * scale;
    style.ChildRounding    = 12.0f * scale;
    style.PopupRounding    = 8.0f * scale;
    style.GrabRounding     = 10.0f * scale;
    style.GrabMinSize      = 14.0f * scale;
    style.FramePadding     = ImVec2(10.0f * scale, 4.0f * scale);
    style.ItemSpacing      = ImVec2(8.0f * scale, 8.0f * scale);
    style.WindowPadding    = ImVec2(16.0f * scale, 14.0f * scale);
    style.ChildBorderSize  = 1.0f;
    style.FrameBorderSize  = 0.0f;
    style.PopupBorderSize  = 1.0f;
    style.ScrollbarSize    = 10.0f * scale;
    style.ScrollbarRounding = 8.0f * scale;

    ImVec4 *c = style.Colors;
    c[ImGuiCol_WindowBg]         = p.window_bg;
    c[ImGuiCol_ChildBg]          = p.card_bg;
    c[ImGuiCol_PopupBg]          = p.card_bg;
    c[ImGuiCol_Text]             = p.text;
    c[ImGuiCol_TextDisabled]     = p.text_muted;
    c[ImGuiCol_Border]           = p.border;
    c[ImGuiCol_BorderShadow]     = ImVec4(0, 0, 0, 0);

    c[ImGuiCol_FrameBg]          = p.surface_bg;
    c[ImGuiCol_FrameBgHovered]   = p.surface_hover;
    c[ImGuiCol_FrameBgActive]    = p.surface_active;

    c[ImGuiCol_SliderGrab]       = p.accent;
    c[ImGuiCol_SliderGrabActive] = p.accent_hover;

    c[ImGuiCol_CheckMark]        = p.accent;

    c[ImGuiCol_Button]           = p.surface_bg;
    c[ImGuiCol_ButtonHovered]    = p.surface_hover;
    c[ImGuiCol_ButtonActive]     = p.surface_active;

    c[ImGuiCol_ScrollbarBg]      = p.window_bg;
    c[ImGuiCol_ScrollbarGrab]    = p.border;
    c[ImGuiCol_ScrollbarGrabHovered] = p.text_muted;
    c[ImGuiCol_ScrollbarGrabActive]  = p.text_muted;

    c[ImGuiCol_Header]           = p.surface_bg;
    c[ImGuiCol_HeaderHovered]    = p.surface_hover;
    c[ImGuiCol_HeaderActive]     = p.surface_active;

    c[ImGuiCol_Separator]        = p.border;

    return p;
}

#endif /* GUI_THEME_H */
