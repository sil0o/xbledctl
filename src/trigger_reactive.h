#ifndef TRIGGER_REACTIVE_H
#define TRIGGER_REACTIVE_H

#include <windows.h>
#include <xinput.h>
#include <cmath>

enum TriggerInputType {
    TRIG_RT = 0,
    TRIG_LT,
    TRIG_RB,
    TRIG_LB,
    TRIG_A,
    TRIG_B,
    TRIG_X,
    TRIG_Y,
    TRIG_COUNT
};

struct TriggerReactiveMonitor {
    HMODULE dll = nullptr;
    DWORD (WINAPI *pXInputGetState)(DWORD, XINPUT_STATE *) = nullptr;
    bool  loaded = false;
    bool  was_pressed = false;
    float envelope = 0.0f;
    ULONGLONG pulse_tick = 0;
};

static inline void TriggerReactiveInit(TriggerReactiveMonitor *m)
{
    if (m->loaded)
        return;

    m->dll = LoadLibraryA("xinput1_4.dll");
    if (!m->dll)
        m->dll = LoadLibraryA("xinput9_1_0.dll");
    if (m->dll) {
        m->pXInputGetState = (DWORD (WINAPI *)(DWORD, XINPUT_STATE *))
            GetProcAddress(m->dll, "XInputGetState");
    }
    m->loaded = true;
}

static inline void TriggerReactiveShutdown(TriggerReactiveMonitor *m)
{
    if (m->dll) {
        FreeLibrary(m->dll);
        m->dll = nullptr;
    }
    m->pXInputGetState = nullptr;
    m->loaded = false;
    m->was_pressed = false;
    m->envelope = 0.0f;
}

static inline bool IsTriggerInputPressed(const XINPUT_GAMEPAD &gp, int input_type, int sensitivity_pct)
{
    /* Trigger pull threshold: 30..160 out of 255 based on sensitivity */
    int trig_thresh = 150 - (sensitivity_pct * 120) / 100;
    if (trig_thresh < 25) trig_thresh = 25;

    switch (input_type) {
    case TRIG_RT: return gp.bRightTrigger > trig_thresh;
    case TRIG_LT: return gp.bLeftTrigger  > trig_thresh;
    case TRIG_RB: return (gp.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
    case TRIG_LB: return (gp.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER)  != 0;
    case TRIG_A:  return (gp.wButtons & XINPUT_GAMEPAD_A) != 0;
    case TRIG_B:  return (gp.wButtons & XINPUT_GAMEPAD_B) != 0;
    case TRIG_X:  return (gp.wButtons & XINPUT_GAMEPAD_X) != 0;
    case TRIG_Y:  return (gp.wButtons & XINPUT_GAMEPAD_Y) != 0;
    default:      return gp.bRightTrigger > trig_thresh;
    }
}

static inline bool IsTriggerActive(TriggerReactiveMonitor *m, int preferred_slot, int input_type, int sensitivity_pct)
{
    if (!m->loaded)
        TriggerReactiveInit(m);
    if (!m->pXInputGetState)
        return false;

    if (sensitivity_pct < 0) sensitivity_pct = 0;
    if (sensitivity_pct > 100) sensitivity_pct = 100;

    XINPUT_STATE st = {};
    if (preferred_slot >= 0 && preferred_slot < 4 && m->pXInputGetState((DWORD)preferred_slot, &st) == ERROR_SUCCESS) {
        return IsTriggerInputPressed(st.Gamepad, input_type, sensitivity_pct);
    }

    for (DWORD i = 0; i < 4; i++) {
        if (m->pXInputGetState(i, &st) == ERROR_SUCCESS) {
            if (IsTriggerInputPressed(st.Gamepad, input_type, sensitivity_pct))
                return true;
        }
    }
    return false;
}

#endif /* TRIGGER_REACTIVE_H */
