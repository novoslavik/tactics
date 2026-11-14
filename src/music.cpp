// Procedural soundtrack.
//
// Two tracks, crossfaded:
//   TRACK_TITLE - a composed orchestral overture (title_theme.cpp)
//   TRACK_GAME  - the generative in-game music below
//
// In-game composer: picks a key, mode, tempo and a 4-chord progression for each "piece",
// writes a short melodic motif and replays it over the chords (diatonically transposed, with
// small variations). Each pass through the progression changes the arrangement: intro with
// harp arpeggios, then melody, bass and a frame drum, then a quieter ending, a pause, and a
// new piece in a related key.
//
// In-game instruments (all synthesized per sample):
//   pad    - two detuned triangle waves + sine sub, low-pass filtered, slow envelope
//   pluck  - Karplus-Strong plucked string (lute / harp)
//   flute  - sine with a few harmonics, vibrato and breath noise
//   bass   - sine + 2nd harmonic
//   drum   - pitch-swept sine plus a noise click
// followed by a Freeverb-style stereo reverb and a soft clipper.
//
// Cost: roughly 1-2% of one CPU core at 44.1 kHz.
#include "music.h"

#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#define MUSIC_FTZ 1  // x86 only; ARM has no denormal slow path to avoid
#endif

#include "dsp.h"
#include "title_theme.h"

using namespace dsp;

namespace {

constexpr int REST = -100;

// ---------------------------------------------------------------- harmony tables

const int MODES[4][7] = {
    {0, 2, 3, 5, 7, 8, 10},  // aeolian (natural minor)
    {0, 2, 3, 5, 7, 9, 10},  // dorian
    {0, 2, 4, 5, 7, 9, 10},  // mixolydian
    {0, 2, 4, 5, 7, 9, 11},  // ionian (major)
};
const float MODE_WEIGHT[4] = {0.35f, 0.30f, 0.20f, 0.15f};

// Progressions as scale degrees (0 = tonic). None of them uses the mode's diminished triad.
const int PROGS[4][4][4] = {
    {{0, 5, 2, 6}, {0, 3, 6, 2}, {0, 6, 5, 6}, {0, 5, 3, 4}},  // aeolian:    i VI III VII ...
    {{0, 3, 0, 6}, {0, 6, 3, 0}, {0, 4, 3, 6}, {0, 2, 3, 0}},  // dorian:     i IV i VII ...
    {{0, 6, 3, 0}, {0, 4, 3, 0}, {0, 3, 6, 3}, {0, 6, 4, 3}},  // mixolydian: I bVII IV I ...
    {{0, 4, 5, 3}, {0, 3, 5, 4}, {5, 3, 0, 4}, {0, 5, 3, 4}},  // ionian:     I V vi IV ...
};

// One-bar rhythms in eighth notes (1 = note starts).
const uint8_t RHYTHMS[8][8] = {
    {1, 0, 0, 0, 1, 0, 1, 0}, {1, 0, 1, 0, 1, 0, 0, 0}, {1, 0, 0, 1, 0, 0, 1, 0}, {1, 0, 0, 0, 0, 0, 1, 1},
    {1, 1, 0, 1, 1, 0, 0, 0}, {0, 0, 1, 0, 1, 0, 1, 0}, {1, 0, 0, 0, 1, 1, 1, 0}, {1, 0, 0, 0, 0, 0, 0, 0},
};
const int ARP_PATTERNS[4][8] = {
    {0, 1, 2, 3, 2, 1, 2, 1}, {0, 2, 1, 3, 0, 2, 1, 3}, {0, 1, 2, 1, 3, 2, 1, 2}, {3, 2, 1, 0, 1, 2, 0, 2}};

// ---------------------------------------------------------------- instruments

struct PadVoice {
    bool active = false, gate = false;
    int note = 0;
    float inc = 0, p1 = 0, p2 = 0, p3 = 0, env = 0, lp = 0, gl = 0.7f, gr = 0.7f;
};

struct Flute {
    bool gate = false;
    int hold = 0;
    float f = 440, target = 440, p = 0, env = 0, vib = 0, vibP = 0, noise = 0, gl = 0.7f, gr = 0.7f;
};

struct Bass {
    float inc = 0, p = 0, level = 0, amp = 0;
};

struct Drum {
    float p = 0, pitch = 0, amp = 0, click = 0, noise = 0;
};

}  // namespace

// ---------------------------------------------------------------- the composer + mixer

struct Music {
    static constexpr int NPAD = 10, NPLUCK = 12;

    int sr = 44100;
    float inv = 1.0f / 44100;
    Rng rng;

    PadVoice pads[NPAD];
    Pluck plucks[NPLUCK];
    Flute flute;
    Bass bass;
    Drum drum;
    Reverb rev;

    // Track mixing.
    TitleTheme* title = nullptr;
    int track = TRACK_TITLE;
    float titleMix = 1, gameMix = 0, xfadeK = 0;
    std::vector<float> titleBuf;

    // Precomputed coefficients.
    float padAtk, padRel, padK = 0.1f, fluteAtk, fluteRel, glideK, vibK, bassDecay, ampSmooth;
    float drumPitchDecay, drumAmpDecay, drumClickDecay, gainK;
    float gain = 0, lfo = 0;
    uint32_t ctrl = 0;

    // Composition state.
    bool firstPiece = true;
    int root = 9, mode = 0, prog[4] = {0, 5, 2, 6};
    double stepLen = 10000, stepClock = 0;
    int step = 0, chord = 0, cycle = 0, nCycles = 4, rest = 0;
    bool melodyOn = false, bassOn = false, arpOn = true, drumOn = false;
    int arpRate = 1, arpPat = 0, instrument = 0, nextPluck = 0, prevDeg = 4;
    bool arpLeft = false;
    int motif[16];

    ~Music() { title_theme_destroy(title); }

    void init(uint32_t seed, int sampleRate) {
        sr = sampleRate;
        inv = 1.0f / sr;
        rng.s = (uint64_t)seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull;
        rng.next();
        padAtk = 1.0f - decay_coef(1.2f, sr);
        padRel = 1.0f - decay_coef(1.6f, sr);
        fluteAtk = 1.0f - decay_coef(0.05f, sr);
        fluteRel = 1.0f - decay_coef(0.12f, sr);
        glideK = 1.0f - decay_coef(0.03f, sr);
        vibK = 1.0f - decay_coef(0.5f, sr);
        bassDecay = decay_coef(1.1f, sr);
        ampSmooth = 1.0f - decay_coef(0.006f, sr);
        drumPitchDecay = decay_coef(0.035f, sr);
        drumAmpDecay = decay_coef(0.16f, sr);
        drumClickDecay = decay_coef(0.005f, sr);
        gainK = 1.0f - decay_coef(0.25f, sr);
        xfadeK = 1.0f - decay_coef(0.9f, sr);  // ~3 s crossfade between tracks
        rev.init(sr, 0.86f, 0.25f);
        title = title_theme_create(sr);
        root = rng.i(12);
        start_piece();
        stepClock = sr * 0.4;  // a short breath before the first chord
    }

    // ---- harmony helpers
    int semis(int deg) const {  // scale degree (any integer) -> semitones above the root
        int o = deg >= 0 ? deg / 7 : -((-deg + 6) / 7);
        return o * 12 + MODES[mode][deg - 7 * o];
    }
    int pc(int deg) const { return ((root + semis(deg)) % 12 + 12) % 12; }  // pitch class
    static int place(int pitchClass, int lo) { return lo + ((pitchClass - lo) % 12 + 12) % 12; }

    // ---- composition
    void start_piece() {
        if (!firstPiece) {
            static const int SHIFTS[] = {5, 7, 2, 10, 9, 3, 0};
            root = (root + SHIFTS[rng.i(7)]) % 12;
        }
        float r = rng.f(), acc = 0;
        mode = 3;
        for (int m = 0; m < 4; ++m)
            if (r < (acc += MODE_WEIGHT[m])) {
                mode = m;
                break;
            }
        const int* p = PROGS[mode][rng.i(4)];
        for (int i = 0; i < 4; ++i) prog[i] = p[i];
        float bpm = rng.range(64.0f, 82.0f);
        stepLen = sr * 60.0 / bpm / 2.0;  // eighth notes
        nCycles = 3 + rng.i(3);
        instrument = (firstPiece || rng.chance(0.55f)) ? 0 : 1;
        arpPat = rng.i(4);
        prevDeg = 4;
        make_motif();
        firstPiece = false;
        cycle = chord = step = 0;
        configure();
    }

    void configure() {  // arrangement for this pass through the progression
        bool first = cycle == 0, last = cycle == nCycles - 1;
        melodyOn = !first;
        bassOn = !first || rng.chance(0.5f);
        drumOn = !first && !last && rng.chance(0.6f);
        arpOn = first || last || rng.chance(0.45f);
        arpRate = melodyOn ? 2 : 1;
        if (cycle >= 2 && rng.chance(0.45f)) vary_motif();
    }

    int toward_chord_tone(int d) {  // nearest of degree offsets 0, 2, 4 (mod 7)
        int r = ((d % 7) + 7) % 7;
        switch (r) {
            case 1: return rng.chance(0.5f) ? d - 1 : d + 1;
            case 3: return rng.chance(0.6f) ? d + 1 : d - 1;
            case 5: return d - 1;
            case 6: return d + 1;
            default: return d;
        }
    }

    void write_bar(int from, int d) {
        static const int STEPS[8] = {-2, -1, -1, 1, 1, 2, -3, 3};
        const uint8_t* rh = RHYTHMS[rng.i(8)];
        for (int s = 0; s < 8; ++s) {
            if (!rh[s]) {
                motif[from + s] = REST;
                continue;
            }
            if (s % 4 == 0 && rng.chance(0.65f))
                d = toward_chord_tone(d);
            else
                d += STEPS[rng.i(8)];
            d = std::clamp(d, -2, 9);
            motif[from + s] = d;
        }
    }

    int last_note(int upto, int fallback) const {
        for (int s = upto; s >= 0; --s)
            if (motif[s] != REST) return motif[s];
        return fallback;
    }

    void make_motif() {
        static const int START[3] = {0, 2, 4};
        write_bar(0, START[rng.i(3)]);
        write_bar(8, last_note(7, 2));
    }
    void vary_motif() { write_bar(8, last_note(7, 2)); }

    // ---- note triggers
    void play_pluck(float midi, float g, float t60, float a, float tone, float pan) {
        plucks[nextPluck].trigger(rng, sr, midi, g, t60, a, tone, pan);
        nextPluck = (nextPluck + 1) % NPLUCK;
    }

    void play_flute(float midi, int lenSteps) {
        float hz = midi_hz(midi);
        if (flute.env < 0.05f) {
            flute.f = hz;
            flute.vib = 0;
        }
        flute.target = hz;
        flute.gate = true;
        flute.hold = std::max(1, (int)(lenSteps * stepLen * 0.92));
        pan_gains(0.1f, flute.gl, flute.gr);
    }

    void play_bass(int midi, float vel) {
        bass.inc = midi_hz((float)midi) * inv;
        bass.level = vel;
    }

    void play_drum(float vel) {
        drum.p = 0;
        drum.pitch = 1;
        drum.amp = std::max(drum.amp, vel);
        drum.click = vel;
    }

    void set_pad_chord(int cd) {
        int notes[5], n = 0;
        for (int t : {0, 2, 4}) notes[n++] = place(pc(cd + t), 55);
        if (rng.chance(0.3f)) notes[n++] = place(pc(cd + 6), 55);  // add the 7th sometimes
        notes[n++] = place(pc(cd), 43);                             // low root
        for (auto& v : pads)
            if (v.active && v.gate && std::find(notes, notes + n, v.note) == notes + n) v.gate = false;
        for (int k = 0; k < n; ++k) {
            bool held = false;
            for (auto& v : pads) held |= v.active && v.gate && v.note == notes[k];
            if (held) continue;  // common tones keep sounding
            PadVoice* slot = nullptr;
            for (auto& v : pads)
                if (!v.active) {
                    slot = &v;
                    break;
                }
            if (!slot)  // steal the quietest released voice
                for (auto& v : pads)
                    if (!v.gate && (!slot || v.env < slot->env)) slot = &v;
            if (!slot) continue;
            if (!slot->active) slot->env = 0;
            slot->active = slot->gate = true;
            slot->note = notes[k];
            slot->inc = midi_hz((float)notes[k]) * inv;
            slot->p1 = rng.f();
            slot->p2 = rng.f();
            pan_gains(rng.range(-0.6f, 0.6f), slot->gl, slot->gr);
        }
    }

    void release_pads() {
        for (auto& v : pads) v.gate = false;
    }

    // ---- sequencer, called on every eighth note
    void on_step() {
        if (rest > 0) {
            if (--rest > 0) return;
            start_piece();
        }
        const int cd = prog[chord];
        const bool cadence = chord == 3;
        if (step == 0) set_pad_chord(cd);

        if (bassOn) {
            if (step == 0)
                play_bass(place(pc(cd), 36), 1.0f);
            else if (step == 8)
                play_bass(place(pc(rng.chance(0.5f) ? cd : cd + 4), 36), 0.8f);
            else if (step == 14 && rng.chance(0.25f))
                play_bass(place(pc(cd + 4), 36), 0.55f);
        }

        if (drumOn) {
            if (step % 8 == 0)
                play_drum(step == 0 ? 1.0f : 0.7f);
            else if (step % 8 == 6 && rng.chance(0.5f))
                play_drum(0.35f);
            else if (step % 8 == 3 && rng.chance(0.25f))
                play_drum(0.2f);
        }

        if (arpOn && step % arpRate == 0) {
            int tones[4];
            tones[0] = place(pc(cd), 60);
            tones[1] = place(pc(cd + 2), tones[0] + 1);
            tones[2] = place(pc(cd + 4), tones[1] + 1);
            tones[3] = tones[0] + 12;
            int idx = ARP_PATTERNS[arpPat][(step / arpRate) % 8];
            float vel = (step % 4 == 0 ? 0.11f : 0.085f) * rng.range(0.85f, 1.1f);
            arpLeft = !arpLeft;
            play_pluck((float)tones[idx], vel, 1.4f, 0.5f, 0.35f, arpLeft ? -0.45f : 0.45f);
        }

        if (melodyOn) {
            int m = motif[step];
            int len = 1;
            if (cadence && step > 8) {
                m = REST;
            } else if (cadence && step == 8) {
                m = rng.chance(0.6f) ? 0 : (rng.chance(0.5f) ? 2 : 4);
                len = 7;
            } else if (m != REST) {
                while (step + len < 16 && motif[step + len] == REST && len < 6) ++len;
                if (step % 4 != 0 && rng.chance(0.12f)) m += rng.chance(0.5f) ? 1 : -1;
                if (step % 4 != 0 && rng.chance(0.08f)) m = REST;
            }
            if (m != REST) {
                int deg = cd + m, best = deg, bestDist = 1000;
                for (int k = -2; k <= 2; ++k) {  // octave closest to the previous note, inside the range
                    int c = deg + 7 * k;
                    if (c < -1 || c > 11) continue;
                    if (std::abs(c - prevDeg) < bestDist) {
                        bestDist = std::abs(c - prevDeg);
                        best = c;
                    }
                }
                prevDeg = best;
                int base = 55 + ((root - 7) % 12 + 12) % 12;  // melody tonic in G3..F#4
                float midi = (float)(base + semis(best));
                float vel = (step % 4 == 0 ? 1.0f : 0.8f) * rng.range(0.85f, 1.05f);
                if (instrument == 0)
                    play_pluck(midi + 12, 0.30f * vel, 2.2f, 0.56f, 0.5f, -0.1f);
                else
                    play_flute(midi + 12, len);
            }
        }

        if (++step == 16) {
            step = 0;
            if (++chord == 4) {
                chord = 0;
                if (++cycle == nCycles) {
                    release_pads();
                    rest = 8;  // about three seconds of reverb tail before the next piece
                } else {
                    configure();
                }
            }
        }
    }

    void control() {  // every 32 samples
        lfo += 32.0f * inv * 0.07f;
        wrap(lfo);
        float cut = 750.0f + 450.0f * fsin(lfo);
        padK = 1.0f - std::exp(-2.0f * PI_F * cut * inv);
    }

    // One sample of the in-game music, before master gain.
    void sample(float& outL, float& outR) {
        float L = 0, R = 0, send = 0;

        for (auto& v : pads) {
            if (!v.active) continue;
            v.env += ((v.gate ? 1.0f : 0.0f) - v.env) * (v.gate ? padAtk : padRel);
            if (!v.gate && v.env < 1e-4f) {
                v.active = false;
                continue;
            }
            v.p1 += v.inc * 1.0035f;
            wrap(v.p1);
            v.p2 += v.inc * 0.9965f;
            wrap(v.p2);
            v.p3 += v.inc * 0.5f;
            wrap(v.p3);
            float s = tri(v.p1) + tri(v.p2) + 0.5f * fsin(v.p3);
            v.lp += (s - v.lp) * padK;
            s = v.lp * v.env * 0.045f;
            L += s * v.gl;
            R += s * v.gr;
            send += s * 0.7f;
        }

        for (auto& v : plucks) {
            if (!v.active) continue;
            float s = v.run();
            L += s * v.gl;
            R += s * v.gr;
            send += s * 0.6f;
        }

        if (flute.gate || flute.env > 1e-5f) {
            if (flute.gate && --flute.hold <= 0) flute.gate = false;
            flute.env += ((flute.gate ? 1.0f : 0.0f) - flute.env) * (flute.gate ? fluteAtk : fluteRel);
            flute.f += (flute.target - flute.f) * glideK;
            flute.vib += (1.0f - flute.vib) * vibK;
            flute.vibP += 5.0f * inv;
            wrap(flute.vibP);
            float f = flute.f * (1.0f + 0.0045f * flute.vib * fsin(flute.vibP));
            flute.p += f * inv;
            wrap(flute.p);
            float s = fsin(flute.p) + 0.18f * fsin(frac(2.0f * flute.p)) + 0.05f * fsin(frac(3.0f * flute.p));
            flute.noise += (rng.sf() - flute.noise) * 0.08f;
            s = (s + flute.noise * 0.35f) * flute.env * 0.13f;
            L += s * flute.gl;
            R += s * flute.gr;
            send += s * 0.5f;
        }

        if (bass.level > 1e-5f || bass.amp > 1e-5f) {
            bass.level *= bassDecay;
            bass.amp += (bass.level - bass.amp) * ampSmooth;
            bass.p += bass.inc;
            wrap(bass.p);
            float s = (fsin(bass.p) + 0.3f * fsin(frac(2.0f * bass.p))) * bass.amp * 0.2f;
            L += s * 0.707f;
            R += s * 0.707f;
            send += s * 0.1f;
        }

        if (drum.amp > 1e-5f) {
            drum.pitch *= drumPitchDecay;
            drum.amp *= drumAmpDecay;
            drum.click *= drumClickDecay;
            drum.p += (52.0f + 90.0f * drum.pitch) * inv;
            wrap(drum.p);
            drum.noise += (rng.sf() - drum.noise) * 0.3f;
            float s = fsin(drum.p) * drum.amp * 0.28f + drum.noise * drum.click * 0.12f;
            L += s * 0.707f;
            R += s * 0.707f;
            send += s * 0.25f;
        }

        float wl, wr;
        rev.run(send, wl, wr);
        outL = L + wl * 0.4f;
        outR = R + wr * 0.4f;
    }
};

Music* music_create(uint32_t seed, int sampleRate) {
    Music* m = new Music;
    m->init(seed, sampleRate);
    return m;
}

void music_destroy(Music* m) { delete m; }

void music_set_track(Music* m, int track) { m->track = track == TRACK_GAME ? TRACK_GAME : TRACK_TITLE; }

void music_render(Music* m, float* out, int frames, float volume) {
    // Flush denormals to zero: decaying strings and reverb tails would otherwise hit the
    // slow path of the FPU.
#ifdef MUSIC_FTZ
    unsigned csr = _mm_getcsr();
    _mm_setcsr(csr | 0x8040);
#endif
    float v = std::clamp(volume, 0.0f, 1.0f);
    float target = 1.5f * v * v;  // perceptual-ish volume curve; full volume is about -19 dBFS RMS

    const bool titleOn = m->track == TRACK_TITLE || m->titleMix > 1e-4f;
    if (titleOn) {
        if ((int)m->titleBuf.size() < frames * 2) m->titleBuf.resize(frames * 2);
        title_theme_render(m->title, m->titleBuf.data(), frames);
    }
    const float tTarget = m->track == TRACK_TITLE ? 1.0f : 0.0f;
    for (int n = 0; n < frames; ++n) {
        m->titleMix += (tTarget - m->titleMix) * m->xfadeK;
        m->gameMix += ((1.0f - tTarget) - m->gameMix) * m->xfadeK;
        float L = 0, R = 0;
        if (m->track == TRACK_GAME || m->gameMix > 1e-4f) {  // the game music only advances while audible
            if (m->stepClock <= 0) {
                m->on_step();
                m->stepClock += m->stepLen;
            }
            m->stepClock -= 1.0;
            if ((m->ctrl++ & 31) == 0) m->control();
            float gl, gr;
            m->sample(gl, gr);
            L += gl * m->gameMix;
            R += gr * m->gameMix;
        }
        if (titleOn) {
            L += m->titleBuf[2 * n] * m->titleMix;
            R += m->titleBuf[2 * n + 1] * m->titleMix;
        }
        m->gain += (target - m->gain) * m->gainK;
        out[2 * n] = soft_clip(L * m->gain);
        out[2 * n + 1] = soft_clip(R * m->gain);
    }
    if (m->track == TRACK_GAME && m->titleMix < 1e-4f) m->titleMix = 0;
#ifdef MUSIC_FTZ
    _mm_setcsr(csr);
#endif
}
