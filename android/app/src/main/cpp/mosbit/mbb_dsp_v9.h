// Mosbit Bajar Balas v1.2 - DSP (Mosbit)
// Deteccion adaptativa: tu disparo = pico muy por encima del volumen promedio del juego,
// con golpe repentino, chasquido agudo (>2 kHz) y centrado. Todo lo demas pasa intacto.
#pragma once
#include <cmath>
#include <vector>
#include <atomic>
#include <algorithm>

namespace mbb {

class Engine {
public:
    std::atomic<float> amount{1.f};   // 0..1  sensibilidad del detector (1 = normal)
    std::atomic<float> reduceDb{-4.f}; // cuanto bajan mis balas (dB); 0 = apagado
    std::atomic<int>   meterDucking{0};
    std::atomic<int>   shotCount{0};
    long long duckedSamples = 0;      // estadistica para pruebas

    Engine() { setSampleRate(48000.0); }
    int latencySamples() const { return look_; }

    void setSampleRate(double fs) {
        fs_ = fs > 0 ? fs : 48000.0;
        look_ = std::max(1, (int)std::lround(0.004 * fs_));
        bufL_.assign(look_ + 1, 0.f); bufR_.assign(look_ + 1, 0.f);
        const float fc = 2000.f;
        hpA_ = std::exp(-2.f * 3.14159265f * fc / (float)fs_);
        reset();
    }
    void reset() {
        std::fill(bufL_.begin(), bufL_.end(), 0.f); std::fill(bufR_.begin(), bufR_.end(), 0.f);
        pos_ = 0; fast_ = slow_ = hf_ = em_ = es_ = 0.f; avg_ = 0.01f; gain_ = 1.f; hold_ = 0; ducking_ = false;
        hpX_ = hpY_ = 0.f;
    }

    void process(float* L, float* R, int n) {
        const float s = std::clamp(amount.load(), 0.f, 1.f);
        const float rdb = reduceDb.load();
        const bool on = s > 0.001f && rdb < -0.1f;
        const float red = rdb <= -59.f ? 0.f : std::pow(10.f, rdb / 20.f);
        // cuanto debe sobresalir del promedio: 0 % -> +20 dB, 100 % -> +11 dB
        const float rel = std::pow(10.f, (20.f - 9.f * s) / 20.f);
        const float floorLin = std::pow(10.f, -12.f / 20.f);  // tus balas siempre suenan fuerte
        const float sideLimit = std::pow(10.f, -0.6f);   // lado al menos 6 dB bajo el centro
        const int holdS = (int)((0.080 + 0.070 * s) * fs_); // 80..150 ms

        const float kFastRel = coef(2.f), kSlow = coef(60.f), kMS = coef(5.f);
        const float kAvg = coef(1500.f), kAvgDuck = coef(8000.f);
        const float kDown = coef(0.5f), kUp = coef(40.f);
        const int size = (int)bufL_.size();

        for (int i = 0; i < n; ++i) {
            const float xl = L[i], xr = R ? R[i] : L[i];
            const float a = std::max(std::fabs(xl), std::fabs(xr));
            fast_ = a > fast_ ? a : a + kFastRel * (fast_ - a);

            const float m = 0.5f * (xl + xr), sd = 0.5f * (xl - xr);
            em_ = m * m + kMS * (em_ - m * m);
            es_ = sd * sd + kMS * (es_ - sd * sd);
            // pasa-altos 2 kHz sobre el centro -> chasquido del disparo
            const float hp = hpA_ * (hpY_ + m - hpX_); hpX_ = m; hpY_ = hp;
            const float ah = std::fabs(hp);
            hf_ = ah > hf_ ? ah : ah + kFastRel * (hf_ - ah);

            const bool centered = es_ <= em_ * sideLimit;
            const bool crack = hf_ > 0.30f * fast_;
            const bool aboveAvg = fast_ > avg_ * rel && fast_ > floorLin;

            if (on) {
                if (!ducking_ && aboveAvg && centered && crack && fast_ > slow_ * 2.0f) {
                    ducking_ = true; hold_ = holdS + look_; shotCount.fetch_add(1, std::memory_order_relaxed);
                } else if (ducking_ && fast_ > avg_ * rel * 0.7f && centered && crack) {
                    hold_ = std::max(hold_, holdS);   // rafaga
                }
            }
            slow_ = fast_ + kSlow * (slow_ - fast_);
            // volumen promedio del juego (casi congelado mientras se baja una bala)
            avg_ = fast_ + (ducking_ ? kAvgDuck : kAvg) * (avg_ - fast_);
            if (avg_ < 0.01f) avg_ = 0.01f;  // piso -40 dBFS: en silencio no se dispara

            float target = 1.f;
            if (on && hold_ > 0) { target = red; --hold_; } else ducking_ = false;
            gain_ = target < gain_ ? target + kDown * (gain_ - target) : target + kUp * (gain_ - target);
            if (gain_ < 0.5f) ++duckedSamples;

            bufL_[pos_] = xl; bufR_[pos_] = xr;
            int rd = pos_ + 1; if (rd >= size) rd = 0;
            const float dl = bufL_[rd], dr = bufR_[rd]; pos_ = rd;
            L[i] = dl * gain_; if (R) R[i] = dr * gain_;
        }
        meterDucking = gain_ < 0.5f ? 1 : 0;
    }

private:
    float coef(float ms) const { return std::exp(-1.0f / (std::max(ms, 0.01f) * 0.001f * (float)fs_)); }
    double fs_ = 48000.0; int look_ = 192;
    std::vector<float> bufL_, bufR_; int pos_ = 0;
    float fast_ = 0, slow_ = 0, hf_ = 0, em_ = 0, es_ = 0, avg_ = 1e-3f, gain_ = 1;
    float hpA_ = 0, hpX_ = 0, hpY_ = 0;
    int hold_ = 0; bool ducking_ = false;
};

} // namespace mbb
