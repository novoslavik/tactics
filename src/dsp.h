#pragma once
// Small DSP building blocks shared by the soundtrack synthesizers (music.cpp, title_theme.cpp).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dsp {

constexpr float PI_F = 3.14159265f;

struct Rng {
    uint64_t s = 1;
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return (uint32_t)(s >> 32);
    }
    float f() { return (next() >> 8) * (1.0f / 16777216.0f); }  // [0, 1)
    float sf() { return f() * 2.0f - 1.0f; }                    // [-1, 1)
    int i(int n) { return (int)(next() % (uint32_t)n); }
    bool chance(float p) { return f() < p; }
    float range(float a, float b) { return a + (b - a) * f(); }
};

inline void wrap(float& p) {
    if (p >= 1.0f) p -= 1.0f;
}
inline float frac(float p) { return p - (float)(int)p; }  // p >= 0

// sin(2*pi*p) for p in [0, 1); parabolic approximation, max error about 0.1%.
inline float fsin(float p) {
    float x = 2.0f * p - 1.0f;
    float y = 4.0f * x * (1.0f - std::fabs(x));  // ~ sin(pi*x)
    y = 0.225f * (y * std::fabs(y) - y) + y;
    return -y;
}
inline float tri(float p) { return 4.0f * std::fabs(p - 0.5f) - 1.0f; }

// Band-limited sawtooth (PolyBLEP). p = phase in [0, 1), dt = phase increment per sample.
inline float saw(float p, float dt) {
    float s = 2.0f * p - 1.0f;
    if (p < dt) {
        float t = p / dt;
        s -= t + t - t * t - 1.0f;
    } else if (p > 1.0f - dt) {
        float t = (p - 1.0f) / dt;
        s -= t * t + t + t + 1.0f;
    }
    return s;
}

inline float midi_hz(float m) { return 440.0f * std::exp2((m - 69.0f) * (1.0f / 12.0f)); }
inline void pan_gains(float pan, float& l, float& r) {  // pan -1..1, constant power
    float a = (pan + 1.0f) * 0.25f * PI_F;
    l = std::cos(a);
    r = std::sin(a);
}
inline float decay_coef(float seconds, int sr) { return std::exp(-1.0f / (seconds * (float)sr)); }
inline float soft_clip(float x) {
    x = std::clamp(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Chamberlin state-variable low-pass, 12 dB/octave. q is damping: 1.4 ~ no resonance.
struct SVF {
    float lp = 0, bp = 0;
    float run(float x, float g, float q) {
        lp += g * bp;
        float hp = x - lp - q * bp;
        bp += g * hp;
        return lp;
    }
};
inline float svf_g(float fc, int sr) { return 2.0f * std::sin(PI_F * std::min(fc, sr / 6.5f) / sr); }

// Karplus-Strong plucked string (lute, harp).
struct Pluck {
    static constexpr int N = 2048, MASK = N - 1;
    bool active = false;
    int w = 0, life = 0;
    float delay = 100, a = 0.5f, decay = 0.999f, prev = 0, gl = 0.7f, gr = 0.7f, gain = 0;
    float buf[N] = {};

    // a: brightness (0.5 dull .. ~0.9 bright); tone: low-pass on the noise burst; t60: ring time.
    void trigger(Rng& rng, int sr, float midi, float g, float t60, float aa, float tone, float pan) {
        float f = midi_hz(midi);
        a = aa;
        delay = std::clamp(sr / f - (1.0f - a), 2.0f, (float)N - 4);
        decay = std::pow(10.0f, -3.0f / (f * t60));
        int len = (int)delay + 2;
        float lp = 0, mean = 0;
        for (int j = 0; j < len; ++j) {
            lp += (rng.sf() - lp) * tone;
            buf[(w - len + j) & MASK] = lp;
            mean += lp;
        }
        mean /= len;
        float sq = 0;
        for (int j = 0; j < len; ++j) {
            float& s = buf[(w - len + j) & MASK];
            s -= mean;
            sq += s * s;
        }
        float norm = 0.4f / std::sqrt(sq / len + 1e-9f);
        for (int j = 0; j < len; ++j) buf[(w - len + j) & MASK] *= norm;
        prev = 0;
        gain = g;
        pan_gains(pan, gl, gr);
        life = (int)(t60 * sr * 1.05f);
        active = true;
    }
    float run() {  // mono sample, gain applied; pan with gl / gr
        float rp = (float)w - delay;
        float fl = std::floor(rp);
        int i0 = (int)fl;
        float fr = rp - fl;
        float s = buf[i0 & MASK] * (1.0f - fr) + buf[(i0 + 1) & MASK] * fr;
        buf[w] = decay * (a * s + (1.0f - a) * prev);
        prev = s;
        w = (w + 1) & MASK;
        if (--life <= 0) active = false;
        return s * gain;
    }
};

struct Comb {
    std::vector<float> b;
    int i = 0;
    float st = 0;
    float run(float x, float fb, float damp) {
        float y = b[i];
        st = y * (1.0f - damp) + st * damp;
        b[i] = x + st * fb;
        if (++i == (int)b.size()) i = 0;
        return y;
    }
};

struct AllPass {
    std::vector<float> b;
    int i = 0;
    float run(float x) {
        float bo = b[i];
        b[i] = x + bo * 0.5f;
        if (++i == (int)b.size()) i = 0;
        return bo - x;
    }
};

// Freeverb: 8 parallel damped combs and 4 series all-passes per channel, mono in, stereo out.
struct Reverb {
    Comb cl[8], cr[8];
    AllPass al[4], ar[4];
    float fb = 0.86f, damp = 0.25f;
    void init(int sr, float roomFb, float damping) {
        fb = roomFb;
        damp = damping;
        const int C[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, A[4] = {556, 441, 341, 225};
        const float k = sr / 44100.0f;
        for (int i = 0; i < 8; ++i) {
            cl[i].b.assign(std::max(1, (int)(C[i] * k)), 0.0f);
            cr[i].b.assign(std::max(1, (int)((C[i] + 23) * k)), 0.0f);
        }
        for (int i = 0; i < 4; ++i) {
            al[i].b.assign(std::max(1, (int)(A[i] * k)), 0.0f);
            ar[i].b.assign(std::max(1, (int)((A[i] + 23) * k)), 0.0f);
        }
    }
    void run(float in, float& l, float& r) {
        in *= 0.03f;
        float L = 0, R = 0;
        for (int i = 0; i < 8; ++i) {
            L += cl[i].run(in, fb, damp);
            R += cr[i].run(in, fb, damp);
        }
        for (int i = 0; i < 4; ++i) {
            L = al[i].run(L);
            R = ar[i].run(R);
        }
        l = L;
        r = R;
    }
};

}  // namespace dsp
