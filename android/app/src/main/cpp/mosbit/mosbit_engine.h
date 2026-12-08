// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Motor Mosbit para Android: misma cadena que Mosbit Premium 13.1 (pasos +18):
//   proteccion NaN -> balas (ducker del disparo propio) -> ganancia del juego * headroom -> pasos -> limitador -1 dBFS
// Se ejecuta en el hilo del decodificador de audio (no en el callback de Oboe). Sin reservas de memoria en process().
#pragma once
#include "mpe_dsp_v13.h"
#include "mbb_dsp_v9.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace mosbit {

struct Limiter {
    static constexpr int kMaxLook = 512;
    float env = 1.f, sr = 48000.f, dl[kMaxLook] = {}, dr[kMaxLook] = {};
    int pos = 0, look = 48;
    void setSampleRate(double fs) {
        sr = (float)fs; look = (int)(0.001 * fs); if(look < 8) look = 8; if(look > kMaxLook) look = kMaxLook;
        std::memset(dl, 0, sizeof dl); std::memset(dr, 0, sizeof dr); pos = 0; env = 1.f;
    }
    void process(float* L, float* R, int n) {
        const float ceil_ = 0.891f, rel = std::exp(-1.f / (0.08f * sr));
        for(int i = 0; i < n; i++) {
            const float pk = std::fmax(std::fabs(L[i]), std::fabs(R[i]));
            const float need = pk > ceil_ ? ceil_ / pk : 1.f;
            env = need < env ? need : need + rel * (env - need);
            const float ol = dl[pos], orr = dr[pos]; dl[pos] = L[i]; dr[pos] = R[i]; pos = (pos + 1) % look;
            L[i] = ol * env; R[i] = orr * env;
        }
    }
};

// Parametros normalizados 0..1 (igual que el panel de PC). De fabrica: pasos +18, alcance 40 %, balas -4 dB, juego -12 dB.
struct Params {
    std::atomic<bool>  enabled{true};
    std::atomic<float> pasos{1.0f}, alcance{0.4f}, balas{0.1667f}, juego{0.6667f};
};

class Engine {
public:
    static constexpr int kChunk = 256;
    Params params;
    std::atomic<int> pasosDetectados{0}, balasDetectadas{0};
    std::atomic<float> picoSalidaDb{-120.f};

    void setFormat(int channels, double rate) {
        channels_ = channels; rate_ = rate; ready_ = (channels == 2 && rate > 8000.0);
        if(ready_) { pasos_.setSampleRate(rate); balas_.setSampleRate(rate); lim_.setSampleRate(rate); }
        mix_ = params.enabled.load() ? 1.f : 0.f;
    }

    // Procesa audio PCM16 estereo intercalado en el lugar.
    void process(int16_t* pcm, size_t samples) {
        if(!ready_ || !pcm) return;
        const float target = params.enabled.load(std::memory_order_relaxed) ? 1.f : 0.f;
        if(target == 0.f && mix_ == 0.f) return;                       // apagado: pasa intacto
        const float p0 = clamp01(params.pasos.load()), p1 = clamp01(params.alcance.load());
        const float p2 = clamp01(params.balas.load()), p4 = clamp01(params.juego.load());
        pasos_.amount = p0 * 18.f / 12.f; pasos_.sens = p1;
        balas_.amount = 1.f; balas_.reduceDb = -24.f * p2;
        const float g = std::pow(10.f, -18.f * p4 / 20.f) * 0.794f;
        const float step = 1.f / (0.02f * (float)rate_);                // 20 ms al prender/apagar (sin clic)
        size_t frames = samples / 2; float pk = 0.f;
        for(size_t o = 0; o < frames; o += kChunk) {
            const int m = (int)((frames - o) < (size_t)kChunk ? (frames - o) : (size_t)kChunk);
            int16_t* s = pcm + 2 * o;
            for(int k = 0; k < m; k++) {
                float l = s[2 * k] * (1.f / 32768.f), r = s[2 * k + 1] * (1.f / 32768.f);
                if(!std::isfinite(l)) { l = 0.f; }
                if(!std::isfinite(r)) { r = 0.f; }
                dryL_[k] = L_[k] = l; dryR_[k] = R_[k] = r;
            }
            balas_.process(L_, R_, m);
            for(int k = 0; k < m; k++) { L_[k] *= g; R_[k] *= g; }
            pasos_.process(L_, R_, m);
            lim_.process(L_, R_, m);
            for(int k = 0; k < m; k++) {
                if(mix_ < target) { mix_ += step; if(mix_ > target) mix_ = target; }
                else if(mix_ > target) { mix_ -= step; if(mix_ < target) mix_ = target; }
                float l = mix_ * L_[k] + (1.f - mix_) * dryL_[k], r = mix_ * R_[k] + (1.f - mix_) * dryR_[k];
                if(!std::isfinite(l)) { l = 0.f; }
                if(!std::isfinite(r)) { r = 0.f; }
                pk = std::fmax(pk, std::fmax(std::fabs(l), std::fabs(r)));
                s[2 * k]     = toI16(l);
                s[2 * k + 1] = toI16(r);
            }
        }
        pasosDetectados.store(pasos_.stepCount.load()); balasDetectadas.store(balas_.shotCount.load());
        picoSalidaDb.store(pk > 1e-6f ? 20.f * std::log10(pk) : -120.f);
    }

private:
    static float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
    static int16_t toI16(float v) { float x = v * 32767.f; if(x > 32767.f) x = 32767.f; if(x < -32768.f) x = -32768.f; return (int16_t)std::lrint(x); }
    mpe::Engine pasos_; mbb::Engine balas_; Limiter lim_;
    float L_[kChunk], R_[kChunk], dryL_[kChunk], dryR_[kChunk];
    float mix_ = 1.f; int channels_ = 0; double rate_ = 48000.0; bool ready_ = false;
};

Engine& global();

} // namespace mosbit
