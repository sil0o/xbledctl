#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "gui_theme.h"
#include "i18n.h"
#include "audio_reactive.h"
#include "trigger_reactive.h"

#include <d3d11.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <dbt.h>
#include <cstdio>
#include <cstring>
#include <cmath>

#pragma comment(lib, "shlwapi.lib")

extern "C" {
#include "xbox_led.h"
}

#define IDI_APP_ICON      101
#define WM_TRAYICON       (WM_USER + 1)
#define WM_WORKER_UPDATE  (WM_USER + 2)
#define ID_TRAY_SHOW      1001
#define ID_TRAY_QUIT      1002

static ID3D11Device           *g_pd3dDevice           = nullptr;
static ID3D11DeviceContext    *g_pd3dDeviceContext     = nullptr;
static IDXGISwapChain         *g_pSwapChain           = nullptr;
static bool                    g_SwapChainOccluded    = false;
static UINT                    g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView *g_mainRenderTargetView = nullptr;

static bool CreateDeviceD3D(HWND hWnd);
static void CleanupDeviceD3D();
static void CreateRenderTarget();
static void CleanupRenderTarget();
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static char g_config_path[MAX_PATH] = {};
static const int MAX_CONTROLLERS = 8;
static const int MAX_PROFILES = 32;

struct ControllerProfile {
    uint64_t device_id;
    int brightness;
    int mode_idx;
};

enum StatusKind {
    STATUS_INFO = 0,
    STATUS_SUCCESS,
    STATUS_WARN,
    STATUS_ERROR
};

static const uint8_t MODE_VALUES[8] = {
    LED_MODE_OFF,
    LED_MODE_ON,
    LED_MODE_BLINK_FAST,
    LED_MODE_BLINK_SLOW,
    LED_MODE_BLINK_CHARGE,
    LED_MODE_FADE_SLOW,
    LED_MODE_FADE_FAST,
    LED_MODE_RAMP_TO_LEVEL
};
static const int MODE_COUNT = 8;

/* Shared state protected by g_state_cs */
static CRITICAL_SECTION  g_state_cs;
static XboxController    g_ctrl;
static ControllerProfile g_profiles[MAX_PROFILES] = {};
static int               g_profile_count = 0;
static uint64_t          g_device_ids[MAX_CONTROLLERS] = {};
static int               g_device_count = 0;
static int               g_selected_device_idx = 0;
static uint64_t          g_selected_device_id = 0;
static uint64_t          g_config_selected_device_id = 0;
static int               g_default_brightness = 43;
static int               g_default_mode_idx = 1;
static int               g_brightness = 43; /* 0..100 percentage */
static int               g_mode_idx = 1;
static int               g_reactive_mode = REACTIVE_OFF;
static int               g_trigger_input = TRIG_RT;
static int               g_sfx_sensitivity = 50;   /* 0..100 */
static int               g_music_sensitivity = 50; /* 0..100 */
static StatusMsgId       g_status_id = MSG_PLUG_USB;
static int               g_status_arg1 = 0;
static int               g_status_arg2 = 0;
static StatusKind        g_status_kind = STATUS_INFO;
static bool              g_controller_present = false;
static bool              g_start_with_windows = true;
static bool              g_minimize_to_tray = true;
static int               g_theme_mode = THEME_SYSTEM;
static int               g_language = LANG_EN;

/* Worker coordination (protected by g_state_cs) */
static HANDLE   g_worker_thread = nullptr;
static HANDLE   g_worker_event = nullptr;
static bool     g_worker_exit = false;
static bool     g_worker_busy = false;
static bool     g_pending_refresh = false;
static bool     g_pending_refresh_apply = false;
static bool     g_pending_apply = false;
static int      g_pending_brightness = 43;
static int      g_pending_mode_idx = 1;
static int      g_pending_reactive_mode = REACTIVE_OFF;
static uint64_t g_pending_device_id = 0;

/* UI / Win32 state (main thread only) */
static NOTIFYICONDATAW g_nid = {};
static HWND            g_hwnd = nullptr;
static HICON           g_hIconBig = nullptr;
static HICON           g_hIconSmall = nullptr;
static UINT            g_msg_taskbar_created = 0;
static bool            g_minimized_to_tray = false;
static int             g_redraw_frames = 3;
static bool            g_device_change_pending = false;
static DWORD           g_device_change_tick = 0;
static bool            g_device_removed = false;
static float           g_dpi_scale = 1.0f;
static bool            g_is_dark = true;
static ThemePalette    g_palette = {};

struct UiSnapshot {
    int         device_count;
    uint64_t    device_ids[MAX_CONTROLLERS];
    int         selected_device_idx;
    uint64_t    selected_device_id;
    int         brightness;
    int         mode_idx;
    int         reactive_mode;
    int         trigger_input;
    int         sfx_sensitivity;
    int         music_sensitivity;
    bool        controller_present;
    bool        worker_busy;
    StatusMsgId status_id;
    int         status_arg1;
    int         status_arg2;
    StatusKind  status_kind;
    bool        start_with_windows;
    bool        minimize_to_tray;
    int         theme_mode;
    int         language;
};

static int ClampBrightness(int value)
{
    if (value < 0) return 0;
    if (value > 100) return 100;
    return value;
}

static int ClampModeIdx(int value)
{
    if (value < 0 || value >= MODE_COUNT) return 1;
    return value;
}

static int ClampThemeMode(int value)
{
    if (value < THEME_SYSTEM || value > THEME_LIGHT) return THEME_SYSTEM;
    return value;
}

static int ClampLanguage(int value)
{
    if (value < 0 || value >= LANG_COUNT) return LANG_EN;
    return value;
}

static int ClampReactiveMode(int value)
{
    if (value < REACTIVE_OFF || value > REACTIVE_MUSIC) return REACTIVE_OFF;
    return value;
}

static int ClampTriggerInput(int value)
{
    if (value < 0 || value >= TRIG_COUNT) return TRIG_RT;
    return value;
}

static int PctToHardwareBrightness(int pct)
{
    pct = ClampBrightness(pct);
    if (pct == 0)
        return 0;
    int hw = (int)lroundf((float)pct * (float)LED_BRIGHTNESS_MAX / 100.0f);
    if (hw < 1) hw = 1;
    if (hw > LED_BRIGHTNESS_MAX) hw = LED_BRIGHTNESS_MAX;
    return hw;
}

static int HardwareToPctBrightness(int hw)
{
    if (hw <= 0) return 0;
    if (hw >= LED_BRIGHTNESS_MAX) return 100;
    return (int)lroundf((float)hw * 100.0f / (float)LED_BRIGHTNESS_MAX);
}

static bool IsSoftwareFadeMode(int mode_idx)
{
    return (mode_idx >= 5 && mode_idx <= 7);
}

static int FindProfileIndexLocked(uint64_t device_id)
{
    for (int i = 0; i < g_profile_count; i++) {
        if (g_profiles[i].device_id == device_id)
            return i;
    }
    return -1;
}

static void SetProfileValueLocked(uint64_t device_id, int brightness, int mode_idx)
{
    if (device_id == 0)
        return;

    int idx = FindProfileIndexLocked(device_id);
    if (idx < 0) {
        if (g_profile_count < MAX_PROFILES) {
            idx = g_profile_count++;
        } else {
            idx = MAX_PROFILES - 1;
        }
        g_profiles[idx].device_id = device_id;
    }

    g_profiles[idx].brightness = ClampBrightness(brightness);
    g_profiles[idx].mode_idx = ClampModeIdx(mode_idx);
}

static bool GetProfileValueLocked(uint64_t device_id, int *brightness, int *mode_idx)
{
    int idx = FindProfileIndexLocked(device_id);
    if (idx < 0)
        return false;

    if (brightness) *brightness = g_profiles[idx].brightness;
    if (mode_idx)   *mode_idx   = g_profiles[idx].mode_idx;
    return true;
}

static void InitConfigPath()
{
    GetModuleFileNameA(nullptr, g_config_path, MAX_PATH);
    PathRemoveFileSpecA(g_config_path);
    strcat_s(g_config_path, "\\xbledctl.ini");
}

static void SaveConfigLocked()
{
    FILE *f = nullptr;
    fopen_s(&f, g_config_path, "w");
    if (!f)
        return;

    fprintf(f, "[xbledctl]\n");
    fprintf(f, "brightness_pct=%d\n", ClampBrightness(g_brightness));
    fprintf(f, "mode=%d\n", ClampModeIdx(g_mode_idx));
    fprintf(f, "reactive_mode=%d\n", ClampReactiveMode(g_reactive_mode));
    fprintf(f, "trigger_input=%d\n", ClampTriggerInput(g_trigger_input));
    fprintf(f, "sfx_sensitivity=%d\n", ClampBrightness(g_sfx_sensitivity));
    fprintf(f, "music_sensitivity=%d\n", ClampBrightness(g_music_sensitivity));
    fprintf(f, "start_with_windows=%d\n", g_start_with_windows ? 1 : 0);
    fprintf(f, "minimize_to_tray=%d\n", g_minimize_to_tray ? 1 : 0);
    fprintf(f, "theme=%d\n", ClampThemeMode(g_theme_mode));
    fprintf(f, "language=%d\n", ClampLanguage(g_language));
    fprintf(f, "selected_controller_id=%016llX\n", (unsigned long long)g_selected_device_id);

    for (int i = 0; i < g_profile_count; i++) {
        fprintf(f, "profile_pct=%016llX,%d,%d\n",
                (unsigned long long)g_profiles[i].device_id,
                ClampBrightness(g_profiles[i].brightness),
                ClampModeIdx(g_profiles[i].mode_idx));
    }

    fclose(f);
}

static void LoadConfigLocked()
{
    g_brightness = HardwareToPctBrightness(LED_BRIGHTNESS_DEFAULT);
    g_mode_idx = 1;
    g_reactive_mode = REACTIVE_OFF;
    g_trigger_input = TRIG_RT;
    g_sfx_sensitivity = 50;
    g_music_sensitivity = 50;
    g_start_with_windows = true;
    g_minimize_to_tray = true;
    g_theme_mode = THEME_SYSTEM;
    g_language = LANG_EN;
    g_config_selected_device_id = 0;
    g_profile_count = 0;

    FILE *f = nullptr;
    fopen_s(&f, g_config_path, "r");
    if (!f) return;

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        int val = 0;
        unsigned long long id = 0;
        int p_brightness = 0;
        int p_mode_idx = 0;
        if (sscanf_s(line, "brightness_pct=%d", &val) == 1)
            g_brightness = ClampBrightness(val);
        else if (sscanf_s(line, "brightness=%d", &val) == 1)
            g_brightness = HardwareToPctBrightness(val);
        else if (sscanf_s(line, "mode=%d", &val) == 1)
            g_mode_idx = ClampModeIdx(val);
        else if (sscanf_s(line, "reactive_mode=%d", &val) == 1)
            g_reactive_mode = ClampReactiveMode(val);
        else if (sscanf_s(line, "trigger_input=%d", &val) == 1)
            g_trigger_input = ClampTriggerInput(val);
        else if (sscanf_s(line, "sound_reactive=%d", &val) == 1)
            g_reactive_mode = (val != 0) ? REACTIVE_SFX : REACTIVE_OFF;
        else if (sscanf_s(line, "sfx_sensitivity=%d", &val) == 1)
            g_sfx_sensitivity = ClampBrightness(val);
        else if (sscanf_s(line, "music_sensitivity=%d", &val) == 1)
            g_music_sensitivity = ClampBrightness(val);
        else if (sscanf_s(line, "sound_sensitivity=%d", &val) == 1) {
            g_sfx_sensitivity = ClampBrightness(val);
            g_music_sensitivity = ClampBrightness(val);
        }
        else if (sscanf_s(line, "start_with_windows=%d", &val) == 1)
            g_start_with_windows = (val != 0);
        else if (sscanf_s(line, "minimize_to_tray=%d", &val) == 1)
            g_minimize_to_tray = (val != 0);
        else if (sscanf_s(line, "theme=%d", &val) == 1)
            g_theme_mode = ClampThemeMode(val);
        else if (sscanf_s(line, "language=%d", &val) == 1)
            g_language = ClampLanguage(val);
        else if (sscanf_s(line, "selected_controller_id=%llx", &id) == 1)
            g_config_selected_device_id = (uint64_t)id;
        else if (sscanf_s(line, "profile_pct=%llx,%d,%d", &id, &p_brightness, &p_mode_idx) == 3)
            SetProfileValueLocked((uint64_t)id, p_brightness, p_mode_idx);
        else if (sscanf_s(line, "profile=%llx,%d,%d", &id, &p_brightness, &p_mode_idx) == 3)
            SetProfileValueLocked((uint64_t)id, HardwareToPctBrightness(p_brightness), p_mode_idx);
    }
    fclose(f);

    g_default_brightness = g_brightness;
    g_default_mode_idx = g_mode_idx;
}

static const char *AUTOSTART_KEY = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const char *AUTOSTART_VAL = "xbledctl";

static void SetAutoStart(bool enable)
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, AUTOSTART_KEY, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
        return;

    if (enable) {
        char exe_path[MAX_PATH];
        GetModuleFileNameA(nullptr, exe_path, MAX_PATH);
        char cmd[MAX_PATH + 32];
        snprintf(cmd, sizeof(cmd), "\"%s\" --minimized", exe_path);
        RegSetValueExA(hKey, AUTOSTART_VAL, 0, REG_SZ, (BYTE *)cmd, (DWORD)strlen(cmd) + 1);
    } else {
        RegDeleteValueA(hKey, AUTOSTART_VAL);
    }
    RegCloseKey(hKey);
}

static bool IsAutoStartEnabled()
{
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, AUTOSTART_KEY, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return false;
    DWORD type = 0, size = 0;
    bool exists = RegQueryValueExA(hKey, AUTOSTART_VAL, nullptr, &type, nullptr, &size) == ERROR_SUCCESS;
    RegCloseKey(hKey);
    return exists;
}

static void AddTrayIcon(HWND hwnd)
{
    memset(&g_nid, 0, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_hIconSmall ? g_hIconSmall : LoadIcon(nullptr, IDI_APPLICATION);
    wcscpy_s(g_nid.szTip, L"Xbox LED Control");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void RemoveTrayIcon()
{
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}

static void MinimizeToTray(HWND hwnd)
{
    ShowWindow(hwnd, SW_HIDE);
    g_minimized_to_tray = true;
}

static void RestoreFromTray(HWND hwnd)
{
    ShowWindow(hwnd, SW_SHOW);
    if (IsIconic(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    g_minimized_to_tray = false;
    g_redraw_frames = 3;
}

static int FindDeviceIndexLocked(uint64_t device_id)
{
    for (int i = 0; i < g_device_count; i++) {
        if (g_device_ids[i] == device_id)
            return i;
    }
    return -1;
}

static void LoadSelectedProfileLocked()
{
    int brightness = g_default_brightness;
    int mode_idx = g_default_mode_idx;

    if (g_selected_device_id != 0)
        GetProfileValueLocked(g_selected_device_id, &brightness, &mode_idx);

    g_brightness = ClampBrightness(brightness);
    g_mode_idx = ClampModeIdx(mode_idx);
}

static void SetDiscoveredDevicesLocked(const uint64_t *device_ids, int count)
{
    if (count < 0) count = 0;
    if (count > MAX_CONTROLLERS) count = MAX_CONTROLLERS;

    g_device_count = count;
    for (int i = 0; i < count; i++)
        g_device_ids[i] = device_ids[i];
    for (int i = count; i < MAX_CONTROLLERS; i++)
        g_device_ids[i] = 0;

    if (count == 0) {
        g_selected_device_idx = 0;
        g_selected_device_id = 0;
        g_controller_present = false;
        return;
    }

    int idx = -1;
    if (g_selected_device_id != 0)
        idx = FindDeviceIndexLocked(g_selected_device_id);
    if (idx < 0 && g_config_selected_device_id != 0)
        idx = FindDeviceIndexLocked(g_config_selected_device_id);
    if (idx < 0)
        idx = 0;

    g_selected_device_idx = idx;
    g_selected_device_id = g_device_ids[idx];
    g_config_selected_device_id = g_selected_device_id;
    g_controller_present = true;
    LoadSelectedProfileLocked();
}

static void SetStatusLocked(StatusMsgId id, StatusKind kind, int arg1 = 0, int arg2 = 0)
{
    g_status_id = id;
    g_status_kind = kind;
    g_status_arg1 = arg1;
    g_status_arg2 = arg2;
}

static void FormatStatusText(const UiSnapshot &snap, const LangStrings *L, char *buf, size_t buf_sz)
{
    switch (snap.status_id) {
    case MSG_PLUG_USB:          snprintf(buf, buf_sz, "%s", L->msg_plug_usb); break;
    case MSG_SEARCHING:         snprintf(buf, buf_sz, "%s", L->msg_searching); break;
    case MSG_DETECTED_APPLYING: snprintf(buf, buf_sz, "%s", L->msg_detected_applying); break;
    case MSG_APPLYING:          snprintf(buf, buf_sz, "%s", L->msg_applying); break;
    case MSG_READY:             snprintf(buf, buf_sz, "%s", L->msg_ready); break;
    case MSG_CONNECTED_APPLIED: snprintf(buf, buf_sz, "%s", L->msg_connected_applied); break;
    case MSG_SOME_APPLIED:      snprintf(buf, buf_sz, "%s", L->msg_some_applied); break;
    case MSG_COULD_NOT_APPLY:   snprintf(buf, buf_sz, "%s", L->msg_could_not_apply); break;
    case MSG_NO_CTRL_SELECTED:  snprintf(buf, buf_sz, "%s", L->msg_no_ctrl_selected); break;
    case MSG_CTRL_UNAVAILABLE:  snprintf(buf, buf_sz, "%s", L->msg_ctrl_unavailable); break;
    case MSG_CTRL_DISCONNECTED: snprintf(buf, buf_sz, "%s", L->msg_ctrl_disconnected); break;
    case MSG_LED_OFF:           snprintf(buf, buf_sz, "%s", L->msg_led_off); break;
    case MSG_LED_SET:           snprintf(buf, buf_sz, L->msg_led_set_fmt, L->modes[ClampModeIdx(snap.status_arg1)], snap.status_arg2); break;
    case MSG_FAILED_UPDATE:     snprintf(buf, buf_sz, "%s", L->msg_failed_update); break;
    case MSG_CTRL_SELECTED:     snprintf(buf, buf_sz, "%s", L->msg_ctrl_selected); break;
    case MSG_SFX_REACTIVE_ON:   snprintf(buf, buf_sz, L->msg_sfx_reactive_fmt, snap.status_arg1); break;
    case MSG_MUSIC_REACTIVE_ON: snprintf(buf, buf_sz, L->msg_music_reactive_fmt, snap.status_arg1); break;
    default:                    snprintf(buf, buf_sz, "%s", L->msg_plug_usb); break;
    }
}

static void NotifyUiUpdate()
{
    if (g_hwnd)
        PostMessageW(g_hwnd, WM_WORKER_UPDATE, 0, 0);
}

static void PostRefreshCommand(bool auto_apply)
{
    EnterCriticalSection(&g_state_cs);
    g_pending_refresh = true;
    if (auto_apply)
        g_pending_refresh_apply = true;
    SetStatusLocked(auto_apply ? MSG_DETECTED_APPLYING : MSG_SEARCHING, STATUS_INFO);
    LeaveCriticalSection(&g_state_cs);

    SetEvent(g_worker_event);
    g_redraw_frames = 3;
}

static void PostApplyCommand()
{
    EnterCriticalSection(&g_state_cs);
    g_pending_apply = true;
    g_pending_brightness = ClampBrightness(g_brightness);
    g_pending_mode_idx = ClampModeIdx(g_mode_idx);
    g_pending_reactive_mode = ClampReactiveMode(g_reactive_mode);
    g_pending_device_id = g_selected_device_id;
    SetStatusLocked(MSG_APPLYING, STATUS_INFO);
    LeaveCriticalSection(&g_state_cs);

    SetEvent(g_worker_event);
    g_redraw_frames = 3;
}

static DWORD WINAPI WorkerThread(LPVOID /*unused*/)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    AudioReactiveMonitor audio = {};
    TriggerReactiveMonitor trig = {};
    bool anim_active = false;
    int anim_reactive_mode = REACTIVE_OFF;
    uint64_t anim_device_id = 0;
    int anim_mode_idx = 1;
    int anim_target_hw = 0;
    int anim_last_hw = -1;
    float anim_dither_err = 0.0f;
    float anim_sfx_env = 0.0f;
    ULONGLONG anim_start_tick = 0;

    auto stop_anim = [&](bool shutdown_reactive) {
        if (anim_active) {
            xbox_close(&g_ctrl);
            anim_active = false;
            anim_reactive_mode = REACTIVE_OFF;
            anim_last_hw = -1;
            anim_dither_err = 0.0f;
            anim_sfx_env = 0.0f;
        }
        if (shutdown_reactive) {
            AudioReactiveShutdown(&audio);
            TriggerReactiveShutdown(&trig);
        }
    };

    for (;;) {
        DWORD wait_ms = anim_active ? (anim_reactive_mode != REACTIVE_OFF ? 8 : 16) : INFINITE;
        DWORD wait_res = WaitForSingleObject(g_worker_event, wait_ms);

        if (wait_res == WAIT_TIMEOUT && anim_active) {
            int step_hw = 0;
            bool finished_ramp = false;

            if (anim_reactive_mode == REACTIVE_SFX) {
                EnterCriticalSection(&g_state_cs);
                int sens = g_sfx_sensitivity;
                int trig_in = ClampTriggerInput(g_trigger_input);
                int slot = g_selected_device_idx;
                LeaveCriticalSection(&g_state_cs);

                /* Always sample audio so noise floor adapts continuously when idle; lock floor while trigger held */
                bool pressed = IsTriggerActive(&trig, slot, trig_in, sens);
                float audio_pulse = AudioReactiveSample(&audio, REACTIVE_SFX, sens, pressed);
                if (pressed && audio_pulse > anim_sfx_env)
                    anim_sfx_env = audio_pulse;
                else
                    anim_sfx_env *= 0.76f;
                if (anim_sfx_env < 0.02f)
                    anim_sfx_env = 0.0f;

                step_hw = (int)lroundf((float)anim_target_hw * anim_sfx_env);
                if (step_hw > anim_target_hw)
                    step_hw = anim_target_hw;
            } else if (anim_reactive_mode == REACTIVE_MUSIC) {
                EnterCriticalSection(&g_state_cs);
                int sens = g_music_sensitivity;
                LeaveCriticalSection(&g_state_cs);

                float pulse = AudioReactiveSample(&audio, REACTIVE_MUSIC, sens, false);
                float curved = powf(pulse, 1.35f);
                float exact_hw = (float)anim_target_hw * curved;
                float val = exact_hw + anim_dither_err;
                step_hw = (int)floorf(val + 0.5f);
                if (step_hw < 0) step_hw = 0;
                if (step_hw > anim_target_hw) step_hw = anim_target_hw;
                anim_dither_err = val - (float)step_hw;
                if (anim_dither_err > 1.0f) anim_dither_err = 1.0f;
                if (anim_dither_err < -1.0f) anim_dither_err = -1.0f;
            } else {
                float elapsed = (float)(GetTickCount64() - anim_start_tick) / 1000.0f;
                float factor = 1.0f;
                const float TWO_PI = 6.2831853f;

                if (anim_mode_idx == 5) {
                    factor = 0.5f * (1.0f - cosf(elapsed * TWO_PI / 4.0f));
                } else if (anim_mode_idx == 6) {
                    factor = 0.5f * (1.0f - cosf(elapsed * TWO_PI / 1.5f));
                } else {
                    float u = elapsed / 1.4f;
                    if (u >= 1.0f) {
                        u = 1.0f;
                        finished_ramp = true;
                    }
                    factor = u * u * (3.0f - 2.0f * u);
                }

                /* Gamma-corrected curve + sub-step error-diffusion dithering */
                float perceptual = powf(factor, 1.8f);
                float exact_hw = 0.0f;
                if (anim_mode_idx == 7) {
                    exact_hw = (float)anim_target_hw * perceptual;
                } else {
                    int min_hw = (anim_target_hw >= 2) ? 1 : 0;
                    exact_hw = (float)min_hw + (float)(anim_target_hw - min_hw) * perceptual;
                }

                if (finished_ramp) {
                    step_hw = anim_target_hw;
                    anim_dither_err = 0.0f;
                } else {
                    float val = exact_hw + anim_dither_err;
                    step_hw = (int)floorf(val + 0.5f);
                    if (step_hw < 0) step_hw = 0;
                    if (step_hw > anim_target_hw) step_hw = anim_target_hw;
                    anim_dither_err = val - (float)step_hw;
                    if (anim_dither_err > 1.0f) anim_dither_err = 1.0f;
                    if (anim_dither_err < -1.0f) anim_dither_err = -1.0f;
                }
            }

            if (step_hw != anim_last_hw) {
                uint8_t mode_val = (step_hw == 0) ? LED_MODE_OFF : LED_MODE_ON;
                if (xbox_set_led(&g_ctrl, mode_val, (uint8_t)step_hw)) {
                    anim_last_hw = step_hw;
                } else {
                    stop_anim(true);
                    EnterCriticalSection(&g_state_cs);
                    SetStatusLocked(MSG_CTRL_DISCONNECTED, STATUS_ERROR);
                    LeaveCriticalSection(&g_state_cs);
                    NotifyUiUpdate();
                    continue;
                }
            }

            if (finished_ramp) {
                stop_anim(false);
            }
            continue;
        }

        if (wait_res != WAIT_OBJECT_0)
            continue;

        for (;;) {
            bool do_exit = false;
            bool do_refresh = false;
            bool do_refresh_apply = false;
            bool do_apply = false;
            int apply_pct = 0;
            int apply_mode_idx = 1;
            int apply_reactive_mode = REACTIVE_OFF;
            uint64_t apply_device_id = 0;

            EnterCriticalSection(&g_state_cs);
            if (g_worker_exit) {
                do_exit = true;
            } else if (g_pending_refresh) {
                do_refresh = true;
                do_refresh_apply = g_pending_refresh_apply;
                g_pending_refresh = false;
                g_pending_refresh_apply = false;
                g_worker_busy = true;
            } else if (g_pending_apply) {
                do_apply = true;
                apply_pct = g_pending_brightness;
                apply_mode_idx = g_pending_mode_idx;
                apply_reactive_mode = g_pending_reactive_mode;
                apply_device_id = g_pending_device_id;
                g_pending_apply = false;
                g_worker_busy = true;
            } else {
                g_worker_busy = false;
            }
            LeaveCriticalSection(&g_state_cs);

            if (do_exit) {
                stop_anim(true);
                CoUninitialize();
                return 0;
            }

            if (!do_refresh && !do_apply) {
                NotifyUiUpdate();
                break;
            }

            if (do_refresh) {
                stop_anim(false);
                uint64_t ids[MAX_CONTROLLERS] = {};
                int count = 0;
                bool found = xbox_enumerate_devices(ids, MAX_CONTROLLERS, &count) && count > 0;

                if (!found) {
                    EnterCriticalSection(&g_state_cs);
                    SetDiscoveredDevicesLocked(ids, 0);
                    SetStatusLocked(MSG_PLUG_USB, STATUS_INFO);
                    LeaveCriticalSection(&g_state_cs);
                } else if (!do_refresh_apply) {
                    EnterCriticalSection(&g_state_cs);
                    SetDiscoveredDevicesLocked(ids, count);
                    SetStatusLocked(MSG_READY, STATUS_SUCCESS);
                    LeaveCriticalSection(&g_state_cs);
                } else {
                    struct PendingProfile {
                        uint64_t id;
                        int pct;
                        int mode_idx;
                    } targets[MAX_CONTROLLERS] = {};

                    EnterCriticalSection(&g_state_cs);
                    SetDiscoveredDevicesLocked(ids, count);
                    int target_count = g_device_count;
                    uint64_t sel_id = g_selected_device_id;
                    int r_mode = ClampReactiveMode(g_reactive_mode);
                    for (int i = 0; i < target_count; i++) {
                        targets[i].id = g_device_ids[i];
                        targets[i].pct = g_default_brightness;
                        targets[i].mode_idx = g_default_mode_idx;
                        GetProfileValueLocked(targets[i].id, &targets[i].pct, &targets[i].mode_idx);
                        targets[i].mode_idx = ClampModeIdx(targets[i].mode_idx);
                        targets[i].pct = ClampBrightness(targets[i].pct);
                        if (targets[i].mode_idx == 0 && r_mode == REACTIVE_OFF)
                            targets[i].pct = 0;
                    }
                    LeaveCriticalSection(&g_state_cs);

                    int applied = 0;
                    int failed = 0;
                    int sel_mode = 1;
                    int sel_hw = 0;
                    for (int i = 0; i < target_count; i++) {
                        int hw = PctToHardwareBrightness(targets[i].pct);
                        if (!xbox_open_device(&g_ctrl, targets[i].id)) {
                            failed++;
                            continue;
                        }
                        bool is_anim = (r_mode != REACTIVE_OFF || IsSoftwareFadeMode(targets[i].mode_idx)) && hw > 0;
                        uint8_t init_mode = is_anim ? LED_MODE_OFF : MODE_VALUES[targets[i].mode_idx];
                        uint8_t init_hw = is_anim ? 0 : (uint8_t)hw;
                        bool ok = xbox_set_led(&g_ctrl, init_mode, init_hw);
                        xbox_close(&g_ctrl);
                        if (ok) {
                            applied++;
                            if (targets[i].id == sel_id) {
                                sel_mode = targets[i].mode_idx;
                                sel_hw = hw;
                            }
                        } else {
                            failed++;
                        }
                    }

                    if (applied > 0 && (r_mode != REACTIVE_OFF || IsSoftwareFadeMode(sel_mode)) && sel_hw > 0) {
                        if (xbox_open_device(&g_ctrl, sel_id)) {
                            anim_active = true;
                            anim_reactive_mode = r_mode;
                            anim_device_id = sel_id;
                            anim_mode_idx = sel_mode;
                            anim_target_hw = sel_hw;
                            anim_last_hw = -1;
                            anim_start_tick = GetTickCount64();
                        }
                    } else {
                        AudioReactiveShutdown(&audio);
                    }

                    EnterCriticalSection(&g_state_cs);
                    if (applied > 0) {
                        if (failed == 0)
                            SetStatusLocked(MSG_CONNECTED_APPLIED, STATUS_SUCCESS);
                        else
                            SetStatusLocked(MSG_SOME_APPLIED, STATUS_WARN);
                    } else {
                        SetStatusLocked(MSG_COULD_NOT_APPLY, STATUS_ERROR);
                    }
                    LeaveCriticalSection(&g_state_cs);
                }
            } else if (do_apply) {
                int mode_idx = ClampModeIdx(apply_mode_idx);
                int r_mode = ClampReactiveMode(apply_reactive_mode);
                int pct = ClampBrightness(apply_pct);
                int send_pct = (mode_idx == 0 && r_mode == REACTIVE_OFF) ? 0 : pct;
                int send_hw = PctToHardwareBrightness(send_pct);

                if (apply_device_id == 0) {
                    stop_anim(true);
                    EnterCriticalSection(&g_state_cs);
                    SetStatusLocked(MSG_NO_CTRL_SELECTED, STATUS_ERROR);
                    LeaveCriticalSection(&g_state_cs);
                } else if ((r_mode != REACTIVE_OFF || IsSoftwareFadeMode(mode_idx)) && send_hw > 0) {
                    bool opened = (anim_active && anim_device_id == apply_device_id && g_ctrl.connected);
                    if (!opened) {
                        stop_anim(false);
                        opened = xbox_open_device(&g_ctrl, apply_device_id);
                    }

                    if (!opened) {
                        stop_anim(true);
                        uint64_t ids[MAX_CONTROLLERS] = {};
                        int count = 0;
                        bool found = xbox_enumerate_devices(ids, MAX_CONTROLLERS, &count) && count > 0;
                        EnterCriticalSection(&g_state_cs);
                        SetDiscoveredDevicesLocked(ids, found ? count : 0);
                        SetStatusLocked(g_controller_present ? MSG_CTRL_UNAVAILABLE : MSG_CTRL_DISCONNECTED,
                                        g_controller_present ? STATUS_WARN : STATUS_ERROR);
                        LeaveCriticalSection(&g_state_cs);
                    } else {
                        bool same_anim = (anim_active && anim_device_id == apply_device_id &&
                                          anim_reactive_mode == r_mode &&
                                          (r_mode != REACTIVE_OFF || anim_mode_idx == mode_idx));
                        anim_active = true;
                        anim_reactive_mode = r_mode;
                        anim_device_id = apply_device_id;
                        anim_mode_idx = mode_idx;
                        anim_target_hw = send_hw;
                        if (!same_anim) {
                            anim_last_hw = -1;
                            anim_start_tick = GetTickCount64();
                        }
                        if (r_mode == REACTIVE_OFF)
                            AudioReactiveShutdown(&audio);

                        EnterCriticalSection(&g_state_cs);
                        SetProfileValueLocked(apply_device_id, send_pct, mode_idx);
                        g_selected_device_id = apply_device_id;
                        g_config_selected_device_id = apply_device_id;
                        if (r_mode == REACTIVE_SFX)
                            SetStatusLocked(MSG_SFX_REACTIVE_ON, STATUS_SUCCESS, send_pct);
                        else if (r_mode == REACTIVE_MUSIC)
                            SetStatusLocked(MSG_MUSIC_REACTIVE_ON, STATUS_SUCCESS, send_pct);
                        else
                            SetStatusLocked(MSG_LED_SET, STATUS_SUCCESS, mode_idx, send_pct);
                        SaveConfigLocked();
                        LeaveCriticalSection(&g_state_cs);
                    }
                } else {
                    stop_anim(true);
                    if (!xbox_open_device(&g_ctrl, apply_device_id)) {
                        uint64_t ids[MAX_CONTROLLERS] = {};
                        int count = 0;
                        bool found = xbox_enumerate_devices(ids, MAX_CONTROLLERS, &count) && count > 0;

                        EnterCriticalSection(&g_state_cs);
                        SetDiscoveredDevicesLocked(ids, found ? count : 0);
                        SetStatusLocked(g_controller_present ? MSG_CTRL_UNAVAILABLE : MSG_CTRL_DISCONNECTED,
                                        g_controller_present ? STATUS_WARN : STATUS_ERROR);
                        LeaveCriticalSection(&g_state_cs);
                    } else {
                        uint8_t hw_mode = (send_hw == 0 || mode_idx == 0) ? LED_MODE_OFF : MODE_VALUES[mode_idx];
                        bool ok = xbox_set_led(&g_ctrl, hw_mode, (uint8_t)send_hw);
                        xbox_close(&g_ctrl);

                        EnterCriticalSection(&g_state_cs);
                        if (ok) {
                            SetProfileValueLocked(apply_device_id, send_pct, mode_idx);
                            g_selected_device_id = apply_device_id;
                            g_config_selected_device_id = apply_device_id;
                            if (send_pct == 0 || mode_idx == 0) {
                                SetStatusLocked(MSG_LED_OFF, STATUS_SUCCESS);
                            } else {
                                SetStatusLocked(MSG_LED_SET, STATUS_SUCCESS, mode_idx, send_pct);
                            }
                            SaveConfigLocked();
                        } else {
                            SetStatusLocked(MSG_FAILED_UPDATE, STATUS_ERROR);
                        }
                        LeaveCriticalSection(&g_state_cs);
                    }
                }
            }

            NotifyUiUpdate();
        }
    }
}

static void ApplyCurrentTheme(HWND hwnd)
{
    EnterCriticalSection(&g_state_cs);
    int mode = g_theme_mode;
    LeaveCriticalSection(&g_state_cs);

    g_is_dark = ResolveIsDarkTheme(mode);
    g_palette = ApplyAppTheme(g_is_dark, g_dpi_scale);
    ApplyWindowTitleBarTheme(hwnd, g_is_dark);
    g_redraw_frames = 3;
}

static void LoadFontsForDpi(ImGuiIO &io, float scale, ImFont **outDefault, ImFont **outSub, ImFont **outBig)
{
    io.Fonts->Clear();

    const ImWchar *ranges = io.Fonts->GetGlyphRangesDefault();
    ImFont *def = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf",  16.0f * scale, nullptr, ranges);
    ImFont *sub = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", 14.5f * scale, nullptr, ranges);
    ImFont *big = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeuib.ttf", 16.5f * scale, nullptr, ranges);

    if (!def) def = io.Fonts->AddFontDefault();
    if (!sub) sub = def;
    if (!big) big = def;

    *outDefault = def;
    *outSub     = sub;
    *outBig     = big;
}

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    if (g_msg_taskbar_created != 0 && msg == g_msg_taskbar_created) {
        AddTrayIcon(hWnd);
        return 0;
    }

    switch (msg) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEWHEEL:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_CHAR:
    case WM_PAINT:
        g_redraw_frames = 3;
        break;

    case WM_WORKER_UPDATE:
        g_redraw_frames = 3;
        return 0;

    case WM_SETTINGCHANGE:
        if (lParam && _wcsicmp((LPCWSTR)lParam, L"ImmersiveColorSet") == 0) {
            EnterCriticalSection(&g_state_cs);
            int mode = g_theme_mode;
            LeaveCriticalSection(&g_state_cs);
            if (mode == THEME_SYSTEM) {
                ApplyCurrentTheme(hWnd);
            }
        }
        return 0;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) {
            EnterCriticalSection(&g_state_cs);
            bool min_tray = g_minimize_to_tray;
            LeaveCriticalSection(&g_state_cs);
            if (min_tray) {
                MinimizeToTray(hWnd);
                return 0;
            }
        }
        g_ResizeWidth  = (UINT)LOWORD(lParam);
        g_ResizeHeight = (UINT)HIWORD(lParam);
        g_redraw_frames = 3;
        return 0;

    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        if ((wParam & 0xfff0) == SC_CLOSE) {
            EnterCriticalSection(&g_state_cs);
            bool min_tray = g_minimize_to_tray;
            LeaveCriticalSection(&g_state_cs);
            if (min_tray) {
                MinimizeToTray(hWnd);
                return 0;
            }
        }
        break;

    case WM_TRAYICON:
        if (lParam == WM_LBUTTONDBLCLK || lParam == WM_LBUTTONUP) {
            RestoreFromTray(hWnd);
        } else if (lParam == WM_RBUTTONUP) {
            EnterCriticalSection(&g_state_cs);
            int lang = g_language;
            LeaveCriticalSection(&g_state_cs);
            const LangStrings *L = GetLangStrings(lang);

            POINT pt;
            GetCursorPos(&pt);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, ID_TRAY_SHOW, L->tray_open);
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, ID_TRAY_QUIT, L->tray_quit);
            SetForegroundWindow(hWnd);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, nullptr);
            DestroyMenu(menu);
        }
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_TRAY_SHOW) RestoreFromTray(hWnd);
        if (LOWORD(wParam) == ID_TRAY_QUIT) {
            RemoveTrayIcon();
            DestroyWindow(hWnd);
        }
        return 0;

    case WM_DEVICECHANGE:
        if (wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVNODES_CHANGED) {
            if (!g_device_change_pending) {
                g_device_change_pending = true;
                g_device_change_tick = GetTickCount();
            }
        }
        if (wParam == DBT_DEVICEREMOVECOMPLETE) {
            g_device_removed = true;
        }
        return 0;

    case WM_DESTROY:
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static ImVec4 StatusKindColor(StatusKind kind, const ThemePalette &p)
{
    switch (kind) {
    case STATUS_SUCCESS: return p.success;
    case STATUS_WARN:    return p.warn;
    case STATUS_ERROR:   return p.error;
    default:             return p.text_muted;
    }
}

static void DrawXboxLedPreview(ImVec2 center, float radius, float intensity, const ThemePalette &p)
{
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (intensity > 0.01f) {
        ImVec4 glow = p.accent_glow;
        glow.w = 0.18f * intensity;
        dl->AddCircleFilled(center, radius * 1.55f, ImGui::ColorConvertFloat4ToU32(glow), 24);
        glow.w = 0.32f * intensity;
        dl->AddCircleFilled(center, radius * 1.25f, ImGui::ColorConvertFloat4ToU32(glow), 24);
    }

    dl->AddCircleFilled(center, radius, ImGui::ColorConvertFloat4ToU32(p.surface_bg), 24);

    if (intensity > 0.01f) {
        ImVec4 core = ImVec4(
            p.accent.x + (p.accent_glow.x - p.accent.x) * intensity,
            p.accent.y + (p.accent_glow.y - p.accent.y) * intensity,
            p.accent.z + (p.accent_glow.z - p.accent.z) * intensity,
            0.35f + 0.65f * intensity
        );
        dl->AddCircleFilled(center, radius * 0.78f, ImGui::ColorConvertFloat4ToU32(core), 24);
    }

    dl->AddCircle(center, radius, ImGui::ColorConvertFloat4ToU32(p.border), 24, 1.5f);
}

static void DrawThemeIcon(ImVec2 center, float radius, int theme_mode, ImU32 col)
{
    ImDrawList *dl = ImGui::GetWindowDrawList();
    if (theme_mode == THEME_LIGHT) {
        dl->AddCircleFilled(center, radius * 0.48f, col, 16);
        for (int i = 0; i < 8; i++) {
            float a = (float)i * (3.14159265f * 0.25f);
            float cs = cosf(a), sn = sinf(a);
            dl->AddLine(
                ImVec2(center.x + cs * radius * 0.68f, center.y + sn * radius * 0.68f),
                ImVec2(center.x + cs * radius * 0.98f, center.y + sn * radius * 0.98f),
                col, 1.5f);
        }
    } else if (theme_mode == THEME_DARK) {
        dl->AddCircle(center, radius * 0.72f, col, 20, 1.6f);
        dl->PathClear();
        dl->PathArcTo(center, radius * 0.48f, -0.7f, 2.5f, 12);
        dl->PathStroke(col, 0, 1.6f);
    } else {
        dl->AddCircle(center, radius * 0.78f, col, 20, 1.5f);
        dl->PathClear();
        dl->PathArcTo(center, radius * 0.72f, -1.570796f, 1.570796f, 12);
        dl->PathFillConvex(col);
    }
}

static void RenderGui(ImFont *fontSub, ImFont *fontBig)
{
    UiSnapshot snap = {};
    EnterCriticalSection(&g_state_cs);
    snap.device_count = g_device_count;
    for (int i = 0; i < MAX_CONTROLLERS; i++)
        snap.device_ids[i] = g_device_ids[i];
    snap.selected_device_idx = g_selected_device_idx;
    snap.selected_device_id = g_selected_device_id;
    snap.brightness = g_brightness;
    snap.mode_idx = g_mode_idx;
    snap.reactive_mode = ClampReactiveMode(g_reactive_mode);
    snap.trigger_input = ClampTriggerInput(g_trigger_input);
    snap.sfx_sensitivity = g_sfx_sensitivity;
    snap.music_sensitivity = g_music_sensitivity;
    snap.controller_present = g_controller_present;
    snap.worker_busy = g_worker_busy;
    snap.status_id = g_status_id;
    snap.status_arg1 = g_status_arg1;
    snap.status_arg2 = g_status_arg2;
    snap.status_kind = g_status_kind;
    snap.start_with_windows = g_start_with_windows;
    snap.minimize_to_tray = g_minimize_to_tray;
    snap.theme_mode = g_theme_mode;
    snap.language = g_language;
    LeaveCriticalSection(&g_state_cs);

    const LangStrings *L = GetLangStrings(snap.language);
    const ThemePalette &p = g_palette;
    const float s = g_dpi_scale;
    const ImGuiWindowFlags no_scroll_flags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    const float pad_x = ImGui::GetStyle().WindowPadding.x;

    char status_buf[160] = {};
    FormatStatusText(snap, L, status_buf, sizeof(status_buf));

    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##main", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | no_scroll_flags);

    /* --- Top Bar: Connection Status + Message (left) & Language Dropdown (right) --- */
    const float lang_w = 110.0f * s;
    ImGui::BeginGroup();
    {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        ImVec2 dotPos = ImGui::GetCursorScreenPos();
        dotPos.x += 6.0f * s;
        dotPos.y += 8.0f * s;
        ImVec4 dotCol = snap.controller_present ? p.success : p.error;
        dl->AddCircleFilled(dotPos, 5.0f * s, ImGui::ColorConvertFloat4ToU32(dotCol), 16);

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 17.0f * s);
        ImGui::PushFont(fontSub);
        ImGui::TextColored(dotCol, "%s", snap.controller_present ? L->connected : L->disconnected);
        ImGui::PopFont();

        ImGui::PushTextWrapPos(ImGui::GetWindowWidth() - pad_x - lang_w - 12.0f * s);
        ImGui::TextColored(StatusKindColor(snap.status_kind, p), "%s", status_buf);
        ImGui::PopTextWrapPos();
    }
    ImGui::EndGroup();

    /* Right-aligned Language Dropdown (no caption) */
    {
        ImGui::SameLine(ImGui::GetWindowWidth() - pad_x - lang_w);
        ImGui::SetNextItemWidth(lang_w);
        int lang_idx = ClampLanguage(snap.language);
        if (ImGui::Combo("##lang_select", &lang_idx, LANGUAGE_NAMES, LANG_COUNT)) {
            EnterCriticalSection(&g_state_cs);
            g_language = ClampLanguage(lang_idx);
            SaveConfigLocked();
            LeaveCriticalSection(&g_state_cs);
            g_redraw_frames = 3;
        }
    }

    ImGui::Spacing();

    /* --- Controller Card (Refresh button on the right) --- */
    ImGui::BeginChild("##ctrl_card", ImVec2(-1, 74.0f * s), ImGuiChildFlags_Borders, no_scroll_flags);
    {
        float cardW = ImGui::GetWindowWidth();
        float rightPad = ImGui::GetStyle().WindowPadding.x;
        float refresh_w = 92.0f * s;
        float refresh_h = 30.0f * s;
        float cardTopY = ImGui::GetCursorPosY();

        ImGui::BeginGroup();
        {
            ImGui::PushFont(fontSub);
            ImGui::TextColored(p.text_muted, "%s", L->section_controller);
            ImGui::PopFont();
            ImGui::Spacing();

            if (snap.device_count > 0) {
                if (snap.device_count == 1) {
                    char cbuf[64];
                    snprintf(cbuf, sizeof(cbuf), L->controller_n, 1);
                    ImGui::Text("%s", cbuf);
                    ImGui::SameLine();
                    ImGui::TextColored(p.text_muted, "(USB)");
                } else {
                    const char *items[MAX_CONTROLLERS] = {};
                    char labels[MAX_CONTROLLERS][64] = {};
                    for (int i = 0; i < snap.device_count; i++) {
                        snprintf(labels[i], sizeof(labels[i]), L->controller_n, i + 1);
                        items[i] = labels[i];
                    }
                    int selected = snap.selected_device_idx;
                    if (selected < 0 || selected >= snap.device_count)
                        selected = 0;

                    ImGui::SetNextItemWidth(cardW - rightPad * 2 - refresh_w - 12.0f * s);
                    ImGui::BeginDisabled(snap.worker_busy);
                    if (ImGui::Combo("##controller_select", &selected, items, snap.device_count)) {
                        if (selected >= 0 && selected < snap.device_count) {
                            EnterCriticalSection(&g_state_cs);
                            g_selected_device_idx = selected;
                            g_selected_device_id = g_device_ids[selected];
                            g_config_selected_device_id = g_selected_device_id;
                            LoadSelectedProfileLocked();
                            SaveConfigLocked();
                            SetStatusLocked(MSG_CTRL_SELECTED, STATUS_INFO);
                            LeaveCriticalSection(&g_state_cs);
                            PostApplyCommand();
                        }
                    }
                    ImGui::EndDisabled();
                }
            } else {
                ImGui::TextColored(p.text_muted, "%s", L->no_controller);
            }
        }
        ImGui::EndGroup();

        ImGui::SameLine(cardW - rightPad - refresh_w);
        ImGui::SetCursorPosY(cardTopY + 8.0f * s);
        ImGui::BeginDisabled(snap.worker_busy);
        if (ImGui::Button(snap.worker_busy ? "..." : L->refresh, ImVec2(refresh_w, refresh_h)))
            PostRefreshCommand(false);
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::Spacing();

    /* --- Brightness Card (no 0%/100% labels, green circle AFTER percentage) --- */
    ImGui::BeginChild("##bright_card", ImVec2(-1, 90.0f * s), ImGuiChildFlags_Borders, no_scroll_flags);
    {
        bool reactive_on = (snap.reactive_mode != REACTIVE_OFF);
        int pct_int = ClampBrightness(snap.brightness);
        float pct_f = (snap.mode_idx == 0 && !reactive_on) ? 0.0f : ((float)pct_int / 100.0f);

        float header_y = ImGui::GetCursorScreenPos().y;
        ImGui::PushFont(fontSub);
        ImGui::TextColored(p.text_muted, "%s", L->section_brightness);
        ImGui::PopFont();

        ImVec2 cardPos = ImGui::GetWindowPos();
        float cardW = ImGui::GetWindowWidth();
        float rightPad = ImGui::GetStyle().WindowPadding.x;
        float circle_r = 7.5f * s;

        char pct_buf[32];
        snprintf(pct_buf, sizeof(pct_buf), "%d%%", pct_int);
        ImGui::PushFont(fontBig);
        ImVec2 textSz = ImGui::CalcTextSize(pct_buf);
        float row_center_y = header_y + textSz.y * 0.5f;
        float pct_x = cardW - rightPad - (circle_r * 2.0f) - 10.0f * s - textSz.x;
        ImGui::SameLine(pct_x);
        ImGui::TextColored((pct_int > 0 && (snap.mode_idx != 0 || reactive_on)) ? p.accent_glow : p.text_muted, "%s", pct_buf);
        ImGui::PopFont();

        ImVec2 previewCenter(cardPos.x + cardW - rightPad - circle_r, row_center_y);
        DrawXboxLedPreview(previewCenter, circle_r, pct_f, p);

        ImGui::Spacing();

        int ui_pct = pct_int;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderInt("##brightness", &ui_pct, 0, 100, "")) {
            EnterCriticalSection(&g_state_cs);
            g_brightness = ClampBrightness(ui_pct);
            LeaveCriticalSection(&g_state_cs);
            g_redraw_frames = 3;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            PostApplyCommand();
        }
    }
    ImGui::EndChild();
    ImGui::Spacing();

    /* --- LED Mode Card (with Gunfire/SFX & Music/Bass radio toggles + Sensitivity) --- */
    ImGui::BeginChild("##mode_card", ImVec2(-1, 166.0f * s), ImGuiChildFlags_Borders, no_scroll_flags);
    {
        float cardW = ImGui::GetWindowWidth();
        float rightPad = ImGui::GetStyle().WindowPadding.x;
        bool reactive_on = (snap.reactive_mode != REACTIVE_OFF);

        ImGui::PushFont(fontSub);
        ImGui::TextColored(p.text_muted, "%s", L->section_led_mode);
        ImGui::PopFont();

        /* Two compact radio toggles on the right: Gunfire/SFX and Music(Bass) */
        float sfx_w = ImGui::CalcTextSize(L->reactive_sfx).x + 26.0f * s;
        float mus_w = ImGui::CalcTextSize(L->reactive_music).x + 26.0f * s;
        float radio_gap = 10.0f * s;
        ImGui::SameLine(cardW - rightPad - sfx_w - radio_gap - mus_w);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * s, 1.0f * s));

        if (ImGui::RadioButton(L->reactive_sfx, snap.reactive_mode == REACTIVE_SFX)) {
            EnterCriticalSection(&g_state_cs);
            g_reactive_mode = (g_reactive_mode == REACTIVE_SFX) ? REACTIVE_OFF : REACTIVE_SFX;
            LeaveCriticalSection(&g_state_cs);
            PostApplyCommand();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", L->reactive_sfx_tip);

        ImGui::SameLine(0, radio_gap);

        if (ImGui::RadioButton(L->reactive_music, snap.reactive_mode == REACTIVE_MUSIC)) {
            EnterCriticalSection(&g_state_cs);
            g_reactive_mode = (g_reactive_mode == REACTIVE_MUSIC) ? REACTIVE_OFF : REACTIVE_MUSIC;
            LeaveCriticalSection(&g_state_cs);
            PostApplyCommand();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", L->reactive_music_tip);

        ImGui::PopStyleVar();

        ImGui::Spacing();

        const int cols = 4;
        const float avail_w = ImGui::GetContentRegionAvail().x;
        const float gap_x = ImGui::GetStyle().ItemSpacing.x;
        const float btn_w = (avail_w - gap_x * (cols - 1)) / (float)cols;
        const float btn_h = 34.0f * s;

        ImGui::BeginDisabled(reactive_on);
        for (int i = 0; i < MODE_COUNT; i++) {
            if (i % cols != 0)
                ImGui::SameLine();

            bool is_active = (!reactive_on && i == snap.mode_idx);
            if (is_active) {
                ImGui::PushStyleColor(ImGuiCol_Button,        p.accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.accent_hover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  p.accent_active);
                ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1, 1, 1, 1));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button,        p.surface_bg);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.surface_hover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  p.surface_active);
                ImGui::PushStyleColor(ImGuiCol_Text,          p.text);
            }

            if (ImGui::Button(L->modes[i], ImVec2(btn_w, btn_h))) {
                EnterCriticalSection(&g_state_cs);
                g_mode_idx = i;
                LeaveCriticalSection(&g_state_cs);
                PostApplyCommand();
            }

            ImGui::PopStyleColor(4);
        }
        ImGui::EndDisabled();

        ImGui::Spacing();

        /* Trigger/Button Input Selector (when Trigger mode is active) + Sensitivity Slider */
        ImGui::BeginDisabled(!reactive_on);
        if (snap.reactive_mode == REACTIVE_SFX) {
            ImGui::TextColored(p.text_muted, "%s", L->trigger_input_label);
            ImGui::SameLine();
            int trig_idx = ClampTriggerInput(snap.trigger_input);
            ImGui::SetNextItemWidth(160.0f * s);
            if (ImGui::Combo("##trigger_input", &trig_idx, L->trigger_inputs, TRIG_COUNT)) {
                EnterCriticalSection(&g_state_cs);
                g_trigger_input = ClampTriggerInput(trig_idx);
                SaveConfigLocked();
                LeaveCriticalSection(&g_state_cs);
                g_redraw_frames = 3;
            }
            ImGui::SameLine(0, 12.0f * s);
        }

        ImGui::TextColored(p.text_muted, "%s", L->sensitivity);
        ImGui::SameLine();
        bool is_music = (snap.reactive_mode == REACTIVE_MUSIC);
        int ui_sens = ClampBrightness(is_music ? snap.music_sensitivity : snap.sfx_sensitivity);
        float sens_pct_w = ImGui::CalcTextSize("100%").x + 6.0f * s;
        float slider_w = ImGui::GetContentRegionAvail().x - sens_pct_w - 6.0f * s;
        ImGui::SetNextItemWidth(slider_w);
        if (ImGui::SliderInt("##sound_sensitivity", &ui_sens, 0, 100, "")) {
            EnterCriticalSection(&g_state_cs);
            if (is_music)
                g_music_sensitivity = ClampBrightness(ui_sens);
            else
                g_sfx_sensitivity = ClampBrightness(ui_sens);
            LeaveCriticalSection(&g_state_cs);
            g_redraw_frames = 3;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            EnterCriticalSection(&g_state_cs);
            SaveConfigLocked();
            LeaveCriticalSection(&g_state_cs);
        }
        ImGui::SameLine();
        ImGui::TextColored(reactive_on ? p.text : p.text_muted, "%d%%", ui_sens);
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    /* --- Preferences & Theme Cycle Footer --- */
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f * s, 2.0f * s));
    float footer_y = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(footer_y + 3.0f * s);

    bool start_win = snap.start_with_windows;
    if (ImGui::Checkbox(L->start_with_windows, &start_win)) {
        SetAutoStart(start_win);
        EnterCriticalSection(&g_state_cs);
        g_start_with_windows = start_win;
        SaveConfigLocked();
        LeaveCriticalSection(&g_state_cs);
    }

    ImGui::SameLine(0, 18.0f * s);
    bool min_tray = snap.minimize_to_tray;
    if (ImGui::Checkbox(L->minimize_to_tray, &min_tray)) {
        EnterCriticalSection(&g_state_cs);
        g_minimize_to_tray = min_tray;
        SaveConfigLocked();
        LeaveCriticalSection(&g_state_cs);
    }
    ImGui::PopStyleVar();

    /* Single cycling theme button with vector icon on bottom-right */
    {
        const char *label = L->themes[ClampThemeMode(snap.theme_mode)];
        const float theme_btn_w = 88.0f * s;
        const float theme_btn_h = 28.0f * s;

        ImGui::SameLine(ImGui::GetWindowWidth() - pad_x - theme_btn_w);
        ImGui::SetCursorPosY(footer_y);

        ImVec2 btnPos = ImGui::GetCursorScreenPos();
        if (ImGui::Button("##theme_cycle", ImVec2(theme_btn_w, theme_btn_h))) {
            int next_mode = (snap.theme_mode + 1) % 3;
            EnterCriticalSection(&g_state_cs);
            g_theme_mode = next_mode;
            SaveConfigLocked();
            LeaveCriticalSection(&g_state_cs);
            ApplyCurrentTheme(g_hwnd);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip(L->theme_tooltip_fmt, label);
        }

        ImU32 iconCol = ImGui::ColorConvertFloat4ToU32(p.text);
        ImVec2 iconCenter(btnPos.x + 17.0f * s, btnPos.y + theme_btn_h * 0.5f);
        DrawThemeIcon(iconCenter, 6.5f * s, ClampThemeMode(snap.theme_mode), iconCol);

        ImVec2 textSz = ImGui::CalcTextSize(label);
        ImVec2 textPos(btnPos.x + 31.0f * s, btnPos.y + (theme_btn_h - textSz.y) * 0.5f);
        ImGui::GetWindowDrawList()->AddText(textPos, iconCol, label);
    }

    ImGui::End();
}

static bool CreateDeviceD3D(HWND hWnd)
{
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED)
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        return false;
    CreateRenderTarget();
    return true;
}

static void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_pSwapChain)        { g_pSwapChain->Release();        g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice)        { g_pd3dDevice->Release();        g_pd3dDevice = nullptr; }
}

static void CreateRenderTarget()
{
    ID3D11Texture2D *pBack = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBack));
    if (pBack) {
        g_pd3dDevice->CreateRenderTargetView(pBack, nullptr, &g_mainRenderTargetView);
        pBack->Release();
    }
}

static void CleanupRenderTarget()
{
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int)
{
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Global\\xbledctl_single_instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"xbledctl", nullptr);
        if (existing)
            PostMessageW(existing, WM_COMMAND, ID_TRAY_SHOW, 0);
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    bool start_minimized = (lpCmdLine && strstr(lpCmdLine, "--minimized") != nullptr);

    InitializeCriticalSection(&g_state_cs);
    xbox_init(&g_ctrl);

    InitConfigPath();
    EnterCriticalSection(&g_state_cs);
    LoadConfigLocked();
    g_start_with_windows = IsAutoStartEnabled();
    LeaveCriticalSection(&g_state_cs);

    g_worker_event = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    g_worker_thread = CreateThread(nullptr, 0, WorkerThread, nullptr, 0, nullptr);

    g_hIconBig = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    g_hIconSmall = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance,
        g_hIconBig, nullptr, nullptr, nullptr, L"xbledctl", g_hIconSmall
    };
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, 540, 488 };
    AdjustWindowRect(&wr, style, FALSE);

    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Xbox LED Control",
        style, CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top,
        nullptr, nullptr, hInstance, nullptr);

    UINT dpi = GetDpiForWindow(g_hwnd);
    g_dpi_scale = (dpi > 0) ? ((float)dpi / 96.0f) : 1.0f;
    if (fabsf(g_dpi_scale - 1.0f) > 0.01f) {
        RECT scaled_wr = { 0, 0, (LONG)lroundf(540.0f * g_dpi_scale), (LONG)lroundf(488.0f * g_dpi_scale) };
        AdjustWindowRectExForDpi(&scaled_wr, style, FALSE, 0, dpi);
        SetWindowPos(g_hwnd, nullptr, 0, 0,
            scaled_wr.right - scaled_wr.left, scaled_wr.bottom - scaled_wr.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    if (!CreateDeviceD3D(g_hwnd)) {
        CleanupDeviceD3D();
        DestroyWindow(g_hwnd);
        UnregisterClassW(wc.lpszClassName, hInstance);
        DeleteCriticalSection(&g_state_cs);
        return 1;
    }

    DEV_BROADCAST_DEVICEINTERFACE dbdi = {};
    dbdi.dbcc_size = sizeof(dbdi);
    dbdi.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
    RegisterDeviceNotification(g_hwnd, &dbdi, DEVICE_NOTIFY_WINDOW_HANDLE | DEVICE_NOTIFY_ALL_INTERFACE_CLASSES);

    AddTrayIcon(g_hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ApplyCurrentTheme(g_hwnd);

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    ImFont *fontDefault = nullptr, *fontSub = nullptr, *fontBig = nullptr;
    LoadFontsForDpi(io, g_dpi_scale, &fontDefault, &fontSub, &fontBig);

    if (start_minimized) {
        MinimizeToTray(g_hwnd);
    } else {
        ShowWindow(g_hwnd, SW_SHOWDEFAULT);
        UpdateWindow(g_hwnd);
    }

    PostRefreshCommand(true);

    bool done = false;
    while (!done) {
        if (g_minimized_to_tray && !g_device_change_pending && !g_device_removed) {
            WaitMessage();
        } else if (g_redraw_frames <= 0 && !g_device_change_pending && !g_device_removed) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
        }

        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done) break;

        if (g_device_removed) {
            g_device_removed = false;
            g_device_change_pending = true;
            g_device_change_tick = GetTickCount();
        }

        if (g_device_change_pending && (GetTickCount() - g_device_change_tick) >= 1000) {
            EnterCriticalSection(&g_state_cs);
            bool busy = g_worker_busy;
            LeaveCriticalSection(&g_state_cs);
            if (!busy) {
                g_device_change_pending = false;
                PostRefreshCommand(true);
            }
        }

        if (g_minimized_to_tray)
            continue;

        if (g_SwapChainOccluded && g_pSwapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
            Sleep(100);
            continue;
        }
        g_SwapChainOccluded = false;

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
            g_redraw_frames = 3;
        }

        if (g_redraw_frames <= 0)
            continue;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::PushFont(fontDefault);
        RenderGui(fontSub, fontBig);
        ImGui::PopFont();

        ImGui::Render();
        const float clear[4] = {
            g_palette.window_bg.x,
            g_palette.window_bg.y,
            g_palette.window_bg.z,
            1.0f
        };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        HRESULT hr = g_pSwapChain->Present(1, 0);
        g_SwapChainOccluded = (hr == DXGI_STATUS_OCCLUDED);
        g_redraw_frames--;
    }

    EnterCriticalSection(&g_state_cs);
    g_worker_exit = true;
    LeaveCriticalSection(&g_state_cs);
    SetEvent(g_worker_event);
    WaitForSingleObject(g_worker_thread, 3000);
    CloseHandle(g_worker_thread);
    CloseHandle(g_worker_event);
    xbox_cleanup(&g_ctrl);
    DeleteCriticalSection(&g_state_cs);

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    DestroyWindow(g_hwnd);
    UnregisterClassW(wc.lpszClassName, hInstance);
    if (g_hIconBig)   DestroyIcon(g_hIconBig);
    if (g_hIconSmall) DestroyIcon(g_hIconSmall);
    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }

    return 0;
}
