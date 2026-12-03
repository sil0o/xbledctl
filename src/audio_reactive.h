#ifndef AUDIO_REACTIVE_H
#define AUDIO_REACTIVE_H

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <cstdint>
#include <cmath>
#include <cstring>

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

    float                noise_floor = 0.01f;
    float                envelope    = 0.0f;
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
    m->is_float = false;

    if (m->wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) {
        m->is_float = true;
    } else if (m->wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE && m->wfx->cbSize >= 22) {
        WAVEFORMATEXTENSIBLE *ext = (WAVEFORMATEXTENSIBLE *)m->wfx;
        if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT))
            m->is_float = true;
    }

    /* 40ms loopback buffer */
    REFERENCE_TIME dur = 400000;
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
    m->envelope = 0.0f;
    m->initialized = true;
    return true;
}

/* Samples current loopback audio and returns a 0.0..1.0 transient pulse level */
static inline float AudioReactiveSample(AudioReactiveMonitor *m, int sensitivity_pct)
{
    if (!m->initialized && !AudioReactiveInit(m))
        return 0.0f;

    if (sensitivity_pct < 0) sensitivity_pct = 0;
    if (sensitivity_pct > 100) sensitivity_pct = 100;
    float sens = (float)sensitivity_pct / 100.0f;

    float frame_peak = 0.0f;
    float energy_sum = 0.0f;
    int   sample_count = 0;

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
            if (m->is_float && m->bits == 32) {
                const float *f = (const float *)data;
                UINT32 total = num_frames * (UINT32)ch;
                for (UINT32 i = 0; i < total; i++) {
                    float v = fabsf(f[i]);
                    if (v > frame_peak) frame_peak = v;
                    energy_sum += v * v;
                }
                sample_count += (int)total;
            } else if (!m->is_float && m->bits == 16) {
                const int16_t *s16 = (const int16_t *)data;
                UINT32 total = num_frames * (UINT32)ch;
                for (UINT32 i = 0; i < total; i++) {
                    float v = fabsf((float)s16[i] / 32768.0f);
                    if (v > frame_peak) frame_peak = v;
                    energy_sum += v * v;
                }
                sample_count += (int)total;
            }
        }

        m->capture->ReleaseBuffer(num_frames);
        hr = m->capture->GetNextPacketSize(&packet_len);
    }

    float rms = (sample_count > 0) ? sqrtf(energy_sum / (float)sample_count) : 0.0f;
    float signal = 0.65f * frame_peak + 0.35f * rms;

    /* Adapt noise floor slowly so steady ambience/wind stays ignored */
    if (signal > m->noise_floor)
        m->noise_floor = m->noise_floor * 0.97f + signal * 0.03f;
    else
        m->noise_floor = m->noise_floor * 0.92f + signal * 0.08f;
    if (m->noise_floor < 0.01f)
        m->noise_floor = 0.01f;

    /* Sensitivity-controlled noise gate + transient threshold */
    float min_gate = 0.14f - sens * 0.125f;
    float ratio_mult = 3.2f - sens * 2.0f;
    float thresh = m->noise_floor * ratio_mult;
    if (min_gate > thresh)
        thresh = min_gate;

    float punch = signal - thresh;
    float target = 0.0f;
    if (punch > 0.0f) {
        float span = 0.28f - sens * 0.20f;
        if (span < 0.04f) span = 0.04f;
        target = punch / span;
        if (target > 1.0f) target = 1.0f;
    }

    /* Fast attack, snappy decay */
    if (target > m->envelope)
        m->envelope = m->envelope * 0.20f + target * 0.80f;
    else
        m->envelope = m->envelope * 0.72f + target * 0.28f;

    if (m->envelope < 0.02f)
        m->envelope = 0.0f;

    return m->envelope;
}

#endif /* AUDIO_REACTIVE_H */
