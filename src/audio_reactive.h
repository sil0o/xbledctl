#ifndef AUDIO_REACTIVE_H
#define AUDIO_REACTIVE_H

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <cstdint>
#include <cmath>
#include <cstring>

enum ReactiveMode {
    REACTIVE_OFF   = 0,
    REACTIVE_SFX   = 1,
    REACTIVE_MUSIC = 2
};

struct AudioReactiveMonitor {
    IMMDeviceEnumerator *enumerator = nullptr;
    IMMDevice           *device     = nullptr;
    IAudioClient        *client     = nullptr;
    IAudioCaptureClient *capture    = nullptr;
    WAVEFORMATEX        *wfx        = nullptr;
    bool                 initialized = false;
    bool                 is_float    = true;
    int                  channels    = 2;
    int                  bits        = 32;
    int                  sample_rate = 48000;

    float                noise_floor = 0.01f;
    float                bass_floor  = 0.01f;
    float                lp_state    = 0.0f;
    float                lp_state2   = 0.0f;
    float                lp_alpha    = 0.02f;
    float                envelope    = 0.0f;
    ULONGLONG            last_trigger_tick = 0;
};

static inline void AudioReactiveShutdown(AudioReactiveMonitor *m)
{
    if (m->client)     { m->client->Stop(); }
    if (m->capture)    { m->capture->Release();    m->capture = nullptr; }
    if (m->client)     { m->client->Release();     m->client = nullptr; }
    if (m->device)     { m->device->Release();     m->device = nullptr; }
    if (m->enumerator) { m->enumerator->Release(); m->enumerator = nullptr; }
    if (m->wfx)        { CoTaskMemFree(m->wfx);    m->wfx = nullptr; }
    m->initialized = false;
}

static inline bool AudioReactiveInit(AudioReactiveMonitor *m)
{
    AudioReactiveShutdown(m);

    HRESULT hr = CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), (void **)&m->enumerator);
    if (FAILED(hr) || !m->enumerator)
        return false;

    hr = m->enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &m->device);
    if (FAILED(hr) || !m->device) {
        AudioReactiveShutdown(m);
        return false;
    }

    hr = m->device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)&m->client);
    if (FAILED(hr) || !m->client) {
        AudioReactiveShutdown(m);
        return false;
    }

    hr = m->client->GetMixFormat(&m->wfx);
    if (FAILED(hr) || !m->wfx) {
        AudioReactiveShutdown(m);
        return false;
    }

    m->channels = m->wfx->nChannels > 0 ? m->wfx->nChannels : 2;
    m->bits = m->wfx->wBitsPerSample;
    m->sample_rate = m->wfx->nSamplesPerSec > 0 ? (int)m->wfx->nSamplesPerSec : 48000;
    m->is_float = false;

    if (m->wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) {
        m->is_float = true;
    } else if (m->wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE && m->wfx->cbSize >= 22) {
        WAVEFORMATEXTENSIBLE *ext = (WAVEFORMATEXTENSIBLE *)m->wfx;
        if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT))
            m->is_float = true;
    }

    /* 110 Hz 2-stage low-pass coefficient (-12 dB/oct) for clean Bass/Kick isolation */
    const float dt = 1.0f / (float)m->sample_rate;
    const float rc = 1.0f / (6.2831853f * 110.0f);
    m->lp_alpha = dt / (rc + dt);

    /* 10ms loopback buffer for minimal latency */
    REFERENCE_TIME dur = 100000;
    hr = m->client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, dur, 0, m->wfx, nullptr);
    if (FAILED(hr)) {
        AudioReactiveShutdown(m);
        return false;
    }

    hr = m->client->GetService(__uuidof(IAudioCaptureClient), (void **)&m->capture);
    if (FAILED(hr) || !m->capture) {
        AudioReactiveShutdown(m);
        return false;
    }

    hr = m->client->Start();
    if (FAILED(hr)) {
        AudioReactiveShutdown(m);
        return false;
    }

    m->noise_floor = 0.015f;
    m->bass_floor = 0.012f;
    m->lp_state = 0.0f;
    m->lp_state2 = 0.0f;
    m->envelope = 0.0f;
    m->last_trigger_tick = 0;
    m->initialized = true;
    return true;
}

/* Samples current loopback audio and returns a 0.0..1.0 pulse level */
static inline float AudioReactiveSample(AudioReactiveMonitor *m, int reactive_mode, int sensitivity_pct, bool trigger_held = false)
{
    if (reactive_mode == REACTIVE_OFF)
        return 0.0f;

    if (!m->initialized && !AudioReactiveInit(m))
        return 0.0f;

    if (sensitivity_pct < 0) sensitivity_pct = 0;
    if (sensitivity_pct > 100) sensitivity_pct = 100;
    float sens = (float)sensitivity_pct / 100.0f;

    float full_peak = 0.0f;
    float full_sq = 0.0f;
    float bass_peak = 0.0f;
    float bass_sq = 0.0f;
    int   frame_count = 0;

    UINT32 packet_len = 0;
    HRESULT hr = m->capture->GetNextPacketSize(&packet_len);
    if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
        AudioReactiveShutdown(m);
        return 0.0f;
    }

    while (SUCCEEDED(hr) && packet_len > 0) {
        BYTE *data = nullptr;
        UINT32 num_frames = 0;
        DWORD flags = 0;

        hr = m->capture->GetBuffer(&data, &num_frames, &flags, nullptr, nullptr);
        if (FAILED(hr)) {
            if (hr == AUDCLNT_E_DEVICE_INVALIDATED)
                AudioReactiveShutdown(m);
            break;
        }

        if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data && num_frames > 0) {
            const int ch = m->channels;
            const float alpha = m->lp_alpha;
            if (m->is_float && m->bits == 32) {
                const float *f = (const float *)data;
                for (UINT32 i = 0; i < num_frames; i++) {
                    float mono = 0.0f;
                    float fmax = 0.0f;
                    for (int c = 0; c < ch; c++) {
                        float s = f[i * (UINT32)ch + (UINT32)c];
                        mono += s;
                        float av = fabsf(s);
                        if (av > fmax) fmax = av;
                    }
                    mono /= (float)ch;
                    if (fmax > full_peak) full_peak = fmax;
                    full_sq += mono * mono;

                    m->lp_state += alpha * (mono - m->lp_state);
                    m->lp_state2 += alpha * (m->lp_state - m->lp_state2);
                    float ab = fabsf(m->lp_state2);
                    if (ab > bass_peak) bass_peak = ab;
                    bass_sq += m->lp_state2 * m->lp_state2;
                }
                frame_count += (int)num_frames;
            } else if (!m->is_float && m->bits == 16) {
                const int16_t *s16 = (const int16_t *)data;
                for (UINT32 i = 0; i < num_frames; i++) {
                    float mono = 0.0f;
                    float fmax = 0.0f;
                    for (int c = 0; c < ch; c++) {
                        float s = (float)s16[i * (UINT32)ch + (UINT32)c] / 32768.0f;
                        mono += s;
                        float av = fabsf(s);
                        if (av > fmax) fmax = av;
                    }
                    mono /= (float)ch;
                    if (fmax > full_peak) full_peak = fmax;
                    full_sq += mono * mono;

                    m->lp_state += alpha * (mono - m->lp_state);
                    m->lp_state2 += alpha * (m->lp_state - m->lp_state2);
                    float ab = fabsf(m->lp_state2);
                    if (ab > bass_peak) bass_peak = ab;
                    bass_sq += m->lp_state2 * m->lp_state2;
                }
                frame_count += (int)num_frames;
            }
        }

        m->capture->ReleaseBuffer(num_frames);
        hr = m->capture->GetNextPacketSize(&packet_len);
    }

    float target = 0.0f;

    if (reactive_mode == REACTIVE_MUSIC) {
        float bass_rms = (frame_count > 0) ? sqrtf(bass_sq / (float)frame_count) : 0.0f;
        float bass_sig = 0.75f * bass_rms + 0.25f * bass_peak;

        /* Slow-moving bass floor so kick/808 hits pop cleanly even in loud rap tracks */
        if (bass_sig > m->bass_floor)
            m->bass_floor = m->bass_floor * 0.992f + bass_sig * 0.008f;
        else
            m->bass_floor = m->bass_floor * 0.950f + bass_sig * 0.050f;
        if (m->bass_floor < 0.005f)
            m->bass_floor = 0.005f;

        float min_gate = 0.035f - sens * 0.030f;
        float ratio_mult = 1.55f - sens * 0.65f;
        float thresh = m->bass_floor * ratio_mult;
        if (min_gate > thresh)
            thresh = min_gate;

        float beat = bass_sig - thresh;
        if (beat > 0.0f) {
            float span = 0.14f - sens * 0.09f;
            if (span < 0.03f) span = 0.03f;
            target = beat / span;
            if (target > 1.0f) target = 1.0f;
        }

        /* Fast-but-smooth musical rise and fluid beat decay */
        if (target > m->envelope)
            m->envelope = m->envelope * 0.45f + target * 0.55f;
        else
            m->envelope *= 0.90f;
    } else {
        /* REACTIVE_SFX: Gunfire / loud transient spikes with real body (rejects thin reload clicks) */
        float full_rms = (frame_count > 0) ? sqrtf(full_sq / (float)frame_count) : 0.0f;
        float bass_rms = (frame_count > 0) ? sqrtf(bass_sq / (float)frame_count) : 0.0f;
        float signal = 0.70f * full_rms + 0.30f * full_peak;
        float bass_sig = 0.60f * bass_rms + 0.40f * bass_peak;

        float min_gate = 0.36f - sens * 0.30f;
        float bass_gate = 0.055f - sens * 0.045f;
        float ratio_mult = 2.8f - sens * 1.3f;
        float thresh = m->noise_floor * ratio_mult;
        if (min_gate > thresh)
            thresh = min_gate;

        ULONGLONG now = GetTickCount64();
        if (trigger_held)
            m->last_trigger_tick = now;
        bool in_cooldown = (m->last_trigger_tick != 0) && ((now - m->last_trigger_tick) < 550);

        /* Lock noise floor while trigger is held + 550ms cooldown so shot echoes never pollute it */
        if (!trigger_held && !in_cooldown && signal <= thresh) {
            if (signal > m->noise_floor)
                m->noise_floor = m->noise_floor * 0.97f + signal * 0.03f;
            else
                m->noise_floor = m->noise_floor * 0.92f + signal * 0.08f;
            if (m->noise_floor < 0.01f)
                m->noise_floor = 0.01f;
        }

        float punch = signal - thresh;
        if (punch > 0.0f && bass_sig >= bass_gate) {
            float span = 0.24f - sens * 0.14f;
            if (span < 0.05f) span = 0.05f;
            target = punch / span;
            if (target > 1.0f) target = 1.0f;
        }

        /* Instant attack (zero fade-in), crisp decay so rapid shots stay distinct */
        if (target > m->envelope)
            m->envelope = target;
        else
            m->envelope *= 0.76f;
    }

    if (m->envelope < 0.02f)
        m->envelope = 0.0f;

    return m->envelope;
}

#endif /* AUDIO_REACTIVE_H */
