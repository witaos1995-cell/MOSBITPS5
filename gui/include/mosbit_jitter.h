// Mosbit PS5 1.1 - buffer de audio sin clics (sin Qt, probado en banco)
// Empuja la red (push) y tira la tarjeta de sonido (pull, callback de SDL).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cmath>

struct MosbitJitterStats { uint64_t underruns=0, trims=0, overflows=0, framesPlayed=0; double targetMs=0, fillMs=0; };

class MosbitJitter {
public:
    void init(int channels, int rate, double baseMs, double maxMs = 90.0) {
        std::lock_guard<std::mutex> l(m);
        ch = channels; sr = rate;
        cap = (size_t)(rate * 0.5);               // 500 ms
        buf.assign(cap * ch, 0);
        rd = wr = fill = 0;
        baseT = (size_t)(rate * baseMs / 1000.0); maxT = (size_t)(rate * maxMs / 1000.0);
        target = baseT; fade = (size_t)(rate * 0.005);   // 5 ms
        priming = true; quietFrames = 0; recentUnder = 0; sinceUnder = 0; st = MosbitJitterStats();
        avgFill = 0; hist.assign((size_t)fade * ch, 0); histPos = 0; sinceStretch = 0;
    }
    // hilo de red
    void push(const int16_t* in, size_t frames) {
        std::lock_guard<std::mutex> l(m);
        if (cap == 0 || frames == 0) return;
        if (frames > cap) { in += (frames - cap) * ch; frames = cap; }
        if (fill + frames > cap) {               // nunca deberia pasar: descarta lo mas viejo con fundido
            size_t drop = fill + frames - cap; skipWithCrossfade(drop); st.overflows++;
        }
        for (size_t i = 0; i < frames; ++i) { std::memcpy(&buf[wr * ch], in + i * ch, sizeof(int16_t) * ch); wr = (wr + 1) % cap; }
        fill += frames;
    }
    // callback de la tarjeta de sonido
    void pull(int16_t* out, size_t frames) {
        std::lock_guard<std::mutex> l(m);
        std::memset(out, 0, frames * ch * sizeof(int16_t));
        if (hist.size() != (size_t)fade * ch) { hist.assign((size_t)fade * ch, 0); histPos = 0; }
        if (cap == 0) return;
        size_t o = 0;
        if (priming) {
            if (fill < target) { tick(frames, false); return; }
            priming = false; fadeInLeft = fade;
            if (fill > target + fade * 2) skipWithCrossfade(fill - target);   // arranca justo en el objetivo
            avgFill = (double)fill;
        }
        // demasiado audio acumulado (red que llega a rafagas o relojes distintos): recorta un poco con fundido
        avgFill = 0.98 * avgFill + 0.02 * (double)fill;
        size_t high = target + (size_t)(sr * 0.015);   // 15 ms de margen sobre el objetivo
        if (avgFill > (double)high && fill > target + fade * 2 + frames) {
            size_t extra = fill - target - frames;
            size_t step = std::min(extra, (size_t)(sr * 0.010));   // max 10 ms por vez
            if (step > fade) { skipWithCrossfade(step); st.trims++; avgFill -= (double)step; }
        }
        // poco audio (la PS5 va un poco mas lenta que el PC): repite 10 ms con fundido en vez de quedarse sin sonido
        if (avgFill < 0.5 * (double)target && fill > fade * 2 && sinceStretch > (size_t)(sr / 5) && fill + (size_t)(sr * 0.010) < cap) {
            stretchWithCrossfade((size_t)(sr * 0.010)); st.trims++; avgFill += sr * 0.010; sinceStretch = 0;
        }
        sinceStretch += frames;
        size_t n = std::min(frames, fill);
        for (size_t i = 0; i < n; ++i, ++o) {
            double g = 1.0;
            if (fadeInLeft) { g = 1.0 - (double)fadeInLeft / (double)fade; --fadeInLeft; }
            for (int c = 0; c < ch; ++c) { out[o * ch + c] = (int16_t)std::lrint(buf[rd * ch + c] * g); hist[histPos * ch + c] = out[o * ch + c]; }
            histPos = (histPos + 1) % fade;
            rd = (rd + 1) % cap;
        }
        fill -= n; st.framesPlayed += n;
        if (n < frames) {                                 // se acabo el audio: cola espejo de 5 ms que baja a cero (sin clic)
            size_t tail = std::min(fade, frames - n);
            for (size_t k = 0; k < tail; ++k) {
                size_t hp = (histPos + fade - 1 - k) % fade;   // recorre hacia atras lo ultimo que sono
                double g = 1.0 - (double)(k + 1) / (double)(tail + 1);
                for (int c = 0; c < ch; ++c) out[(n + k) * ch + c] = (int16_t)std::lrint(hist[hp * ch + c] * g);
            }
            priming = true; st.underruns++; recentUnder++;
            if (recentUnder >= 2 && target < maxT) { target = std::min(maxT, target + (size_t)(sr * 0.010)); recentUnder = 0; }
            sinceUnder = 0;
        }
        tick(frames, n == frames);
    }
    MosbitJitterStats stats() { std::lock_guard<std::mutex> l(m); MosbitJitterStats s = st; s.targetMs = 1000.0 * target / sr; s.fillMs = 1000.0 * fill / sr; return s; }
    double latencyMs() { std::lock_guard<std::mutex> l(m); return 1000.0 * fill / sr; }
private:
    void tick(size_t frames, bool ok) {
        sinceUnder += frames;
        if (sinceUnder > (size_t)sr * 10) recentUnder = 0;                 // 10 s sin cortes: olvida
        if (ok && sinceUnder > (size_t)sr * 60 && target > baseT) {          // 60 s perfecto: baja 5 ms
            target = std::max(baseT, target - (size_t)(sr * 0.005)); sinceUnder = (size_t)sr * 50; }
    }
    // vuelve atras 'step' muestras ya tocadas, mezclando 5 ms (estira el audio sin clic)
    void stretchWithCrossfade(size_t step) {
        size_t f = fade;
        for (size_t i = 0; i < f; ++i) {
            size_t a = (rd + i) % cap, b = (rd + cap - step + i) % cap;
            double w = (double)(i + 1) / (double)(f + 1);
            for (int c = 0; c < ch; ++c) buf[b * ch + c] = (int16_t)std::lrint(buf[a * ch + c] * (1.0 - w) + buf[b * ch + c] * w);
        }
        rd = (rd + cap - step) % cap; fill += step;
    }
    // salta 'step' muestras mezclando 5 ms del audio actual con el de destino (sin clic)
    void skipWithCrossfade(size_t step) {
        if (step >= fill) { rd = wr; fill = 0; return; }
        size_t f = std::min(fade, fill - step);
        for (size_t i = 0; i < f; ++i) {
            size_t a = (rd + i) % cap, b = (rd + step + i) % cap;
            double w = (double)(i + 1) / (double)(f + 1);
            for (int c = 0; c < ch; ++c) buf[b * ch + c] = (int16_t)std::lrint(buf[a * ch + c] * (1.0 - w) + buf[b * ch + c] * w);
        }
        rd = (rd + step) % cap; fill -= step;
    }
    std::mutex m; std::vector<int16_t> buf; size_t cap=0, rd=0, wr=0, fill=0, baseT=0, maxT=0, target=0, fade=0;
    int ch=2, sr=48000; bool priming=true; size_t fadeInLeft=0, quietFrames=0, recentUnder=0, sinceUnder=0; double avgFill=0; MosbitJitterStats st; std::vector<int16_t> hist; size_t histPos=0, sinceStretch=0;
};
