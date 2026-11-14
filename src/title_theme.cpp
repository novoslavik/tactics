// Title theme: "The Journey Begins", an original 32-bar overture in D major, 66 BPM (~116 s).
//
//   Bars  1-8   Dawn       low strings drone on D, harp arpeggios, a solo horn calls (rising
//                          fifth), strings enter; timpani roll and cymbal swell lead into...
//   Bars  9-16  The road   violins sing the main theme over a walking-down bass, horns hold
//                          the harmony, timpani on every bar.
//   Bars 17-24  The land   full orchestra: theme in violins + horns in octaves, low brass,
//                          timpani on 1 and 3, climbing to Bb - C - D for the climax.
//   Bars 25-32  Horizon    the horn call echoes softly, strings settle on A, and the piece
//                          loops back to the dawn.
//
// The score is written below as text (note names and beat lengths) and turned into timed
// events. Each instrument is synthesized per sample:
//   strings - five detuned band-limited saws per note (ensemble), vibrato, low-pass filter
//   drums   - war drums: pitch-dropping sine + overtone + stick slap, doubled for a section
//   horns   - two saws + sine through a 4-pole low-pass that opens with loudness, pitch scoop
//   harp    - Karplus-Strong plucked string
//   timpani - three inharmonic sine partials with a pitch drop and a felt thump
//   cymbals - high-passed noise: crashes and reverse swells
// then a pre-delayed hall reverb.
#include "title_theme.h"

#include <cstdlib>
#include <initializer_list>
#include <utility>

#include "dsp.h"

using namespace dsp;

namespace {

constexpr float BPM = TITLE_THEME_BPM;
constexpr float MASTER = 0.34f;  // a little louder than the in-game music, without clipping

enum Inst : uint8_t { I_STR, I_HORN, I_HARP, I_TIMP, I_CYM_SWELL, I_CYM_CRASH, I_TAIKO };
enum TaikoKind : uint8_t { TK_BIG, TK_MID, TK_LAYER };
enum Part : uint8_t { VLN1, VLN2, VLA, CELLO, CBASS, HORN_SOLO, HORN_SECT, LOW_BRASS, NPARTS };

struct PartInfo {
    float cutoff, gain, pan, atk, rel;
};
// Strings are kept soft and dark (slow bow attacks, long releases) so they carry the
// harmony without buzzing; the drums and horns are the stars.
const PartInfo PARTS[NPARTS] = {
    {2000, 0.16f, -0.45f, 0.18f, 0.60f},  // VLN1 - melody, played an octave low (G3-D5)
    {1500, 0.12f, -0.20f, 0.30f, 0.80f},  // VLN2 - doubles the melody another octave down
    {1300, 0.10f, 0.05f, 0.65f, 1.20f},   // VLA - harmony, C3-B3
    {1100, 0.19f, 0.35f, 0.65f, 1.20f},   // CELLO
    {650, 0.26f, 0.50f, 0.65f, 1.30f},    // CBASS
    {2300, 0.26f, 0.20f, 0.07f, 0.30f},   // HORN_SOLO
    {2100, 0.19f, 0.30f, 0.12f, 0.40f},   // HORN_SECT
    {1300, 0.19f, 0.10f, 0.12f, 0.45f},   // LOW_BRASS
};

// ---------------------------------------------------------------- the score

struct BarChord {
    const char* bass;
    const char* tones;
};
const BarChord BARS[32] = {
    {"D2", "D A E"}, {"D2", "D A E"}, {"D2", "D A E"}, {"D2", "D A E"},              // dawn
    {"B1", "B D F#"}, {"G1", "G B D"}, {"A1", "A D E"}, {"A1", "A C# E"},            //
    {"D2", "D F# A"}, {"C#2", "A C# E"}, {"B1", "B D F#"}, {"G1", "G B D"},          // the road
    {"F#1", "D F# A"}, {"G1", "G B D"}, {"E1", "E G B D"}, {"A1", "A C# E G"},       //
    {"G1", "G B D"}, {"F#1", "D F# A"}, {"E1", "E G B"}, {"A1", "A C# E"},           // the land
    {"Bb1", "Bb D F"}, {"C2", "C E G"}, {"D2", "D F# A"}, {"D2", "D F# A"},          //
    {"D2", "D F# A"}, {"D2", "G B D"}, {"D2", "D F# A"}, {"D2", "G B D"},            // horizon
    {"B1", "B D F#"}, {"G1", "G B D"}, {"A1", "A D E"}, {"A1", "A C# E"},            //
};

// Melodies: NOTE:BEATS, R = rest, | = bar line (for reading only).
const char* HORN_CALL = "D4:1 A4:3 | G4:1 F#4:1 E4:1 F#4:1 | D4:1 F#4:2 B4:1 | A4:2 G4:2";
const char* THEME_A1 = "F#5:2 E5:1 D5:1 | E5:3 A4:1 | D5:1 E5:1 F#5:1 A5:1 | G5:3 D5:1";
const char* THEME_A2 = "F#5:1 E5:1 D5:1 A5:1 | B5:2 A5:1 G5:1 | F#5:1 G5:1 E5:2 | E5:2 C#5:1 E5:1";
const char* THEME_B = "D5:1 G5:2 A5:1 | F#5:3 D5:1 | E5:1 G5:1 B5:1 A5:1 | A5:4 | "
                      "F5:2 D5:1 F5:1 | G5:2 E5:1 G5:1 | A5:2 F#5:1 A5:1 | D6:4";
const char* HORN_ECHO = "D4:1 A4:3 | G4:1 F#4:1 E4:1 F#4:1 | D4:1 A4:3 | B4:4";

int parse_pc(const char*& s) {
    static const int PC[7] = {9, 11, 0, 2, 4, 5, 7};  // A..G
    int pc = PC[*s - 'A'];
    ++s;
    if (*s == '#') {
        ++pc;
        ++s;
    } else if (*s == 'b') {
        --pc;
        ++s;
    }
    return (pc + 12) % 12;
}
int parse_note(const char*& s) {  // "F#5" -> MIDI 78
    int pc = parse_pc(s), oct = 0;
    while (*s >= '0' && *s <= '9') oct = oct * 10 + (*s++ - '0');
    return 12 * (oct + 1) + pc;
}
int place(int pc, int lo) { return lo + ((pc - lo) % 12 + 12) % 12; }  // pitch class into [lo, lo+12)
double bar(int b) { return (b - 1) * 4.0; }                               // 1-based bar -> beat

struct Ev {
    double beat, beats;
    float midi, vel, velEnd;
    uint8_t inst, part;
    bool pad;  // sustained chord tone; merged with the same note in the next bar
};

struct ScoreBuilder {
    std::vector<Ev> ev;

    void note(double beat, double beats, int midi, float vel, Inst inst, uint8_t part, bool pad = false,
              float velEnd = -1) {
        ev.push_back({beat, beats, (float)midi, vel, velEnd < 0 ? vel : velEnd, (uint8_t)inst, part, pad});
    }
    void line(double beat, const char* s, Inst inst, Part part, float vel, int transpose, float legato) {
        while (*s) {
            if (*s == ' ' || *s == '|') {
                ++s;
                continue;
            }
            bool rest = *s == 'R';
            int midi = 0;
            if (rest)
                ++s;
            else
                midi = parse_note(s);
            double len = 1;
            if (*s == ':') {
                char* end = nullptr;
                len = std::strtod(s + 1, &end);
                s = end;
            }
            if (!rest) note(beat, len * legato, midi + transpose, vel, inst, part);
            beat += len;
        }
    }
    void timp(double beat, int midi, float vel) { note(beat, 1, midi, vel, I_TIMP, 0); }
    void roll(double beat, double beats, int midi, float v0, float v1) {
        int n = (int)(beats * 12);
        for (int k = 0; k < n; ++k) {
            float t = n > 1 ? (float)k / (n - 1) : 1.0f;
            timp(beat + k / 12.0, midi, (v0 + (v1 - v0) * t) * (k % 2 ? 0.85f : 1.0f));
        }
    }

    void build() {
        auto tp = [](int b) {  // timpani pitch for a bar: its bass note in A1..G#2
            const char* s = BARS[b - 1].bass;
            return place(parse_note(s) % 12, 33);
        };
        for (int b = 1; b <= 32; ++b) {
            const double t = bar(b);
            const char* bs = BARS[b - 1].bass;
            const int bass = parse_note(bs);
            int pcs[4], n = 0;
            for (const char* s = BARS[b - 1].tones; *s;) {
                if (*s == ' ') {
                    ++s;
                    continue;
                }
                pcs[n++] = parse_pc(s);
            }
            const int sec = (b - 1) / 8;
            const float x0 = ((b - 1) % 8) / 8.0f, x1 = ((b - 1) % 8 + 1) / 8.0f;  // progress through section

            // Low strings: crescendo in the dawn, full in the middle, fading on the horizon.
            auto low = [&](float x) { return sec == 0 ? 0.28f + 0.30f * x : sec == 1 ? 0.6f : sec == 2 ? 0.85f : 0.55f - 0.3f * x; };
            note(t, 4, bass, low(x0), I_STR, CBASS, true, low(x1));
            note(t, 4, bass + 12, low(x0) * 0.9f, I_STR, CELLO, true, low(x1) * 0.9f);
            if (b <= 4) note(t, 4, bass + 19, low(x0) * 0.6f, I_STR, CELLO, true, low(x1) * 0.6f);  // open fifth

            // Middle strings hold the chord from bar 5.
            if (b >= 5) {
                auto mid = [&](float x) { return sec == 0 ? 0.22f + 0.25f * x : sec == 1 ? 0.45f : sec == 2 ? 0.62f : 0.45f - 0.22f * x; };
                for (int k = 0; k < n; ++k) note(t, 4, place(pcs[k], 48), mid(x0), I_STR, VLA, true, mid(x1));
            }
            // Horns hold the harmony under the first statement of the theme.
            if (sec == 1)
                for (int k = 0; k < std::min(n, 3); ++k) note(t, 4, place(pcs[k], 50), 0.32f, I_HORN, HORN_SECT, true);
            // Low brass on the bass line in the climax.
            if (sec == 2) note(t, 4, place(bass % 12, 41), 0.55f, I_HORN, LOW_BRASS, true);

            // Harp arpeggios: chord tones from D4 up, rising and falling in eighth notes.
            if (sec != 2) {
                int tones[16], nt = 0;
                for (int m = 62; m < 86 && nt < 16; ++m)
                    for (int k = 0; k < n; ++k)
                        if (m % 12 == pcs[k]) tones[nt++] = m;
                static const int PAT[8] = {0, 1, 2, 3, 4, 5, 4, 3};
                float hv = sec == 0 ? 0.34f : sec == 1 ? 0.22f : 0.30f;
                for (int k = 0; k < 8 && nt; ++k)
                    note(t + k * 0.5, 2.0, tones[std::min(PAT[k], nt - 1)], hv * (k == 0 ? 1.15f : 1.0f), I_HARP, 0);
            }
        }

        // Melodies.
        // Melody notes overlap slightly (legato > 1) so the line flows instead of re-bowing.
        line(bar(3), HORN_CALL, I_HORN, HORN_SOLO, 0.62f, 0, 0.94f);
        // Strings play the theme an octave below where it is written, with a second line
        // another octave down, for a deep, warm sound.
        line(bar(9), THEME_A1, I_STR, VLN1, 0.72f, -12, 1.06f);
        line(bar(13), THEME_A2, I_STR, VLN1, 0.76f, -12, 1.06f);
        line(bar(13), THEME_A2, I_STR, VLN2, 0.40f, -24, 1.06f);
        line(bar(17), THEME_B, I_STR, VLN1, 0.85f, -12, 1.06f);
        line(bar(17), THEME_B, I_STR, VLN2, 0.55f, -24, 1.06f);
        line(bar(17), THEME_B, I_HORN, HORN_SECT, 0.85f, -12, 0.95f);
        line(bar(25), HORN_ECHO, I_HORN, HORN_SOLO, 0.42f, 0, 0.94f);

        // Timpani.
        timp(bar(1), 38, 0.30f);
        roll(bar(7), 8, 33, 0.05f, 0.55f);
        timp(bar(9), 38, 0.75f);
        for (int b = 10; b <= 16; ++b) timp(bar(b), tp(b), 0.5f);
        roll(bar(16) + 2, 2, tp(16), 0.2f, 0.6f);
        for (int b = 17; b <= 24; ++b) {
            if (b == 22) {
                roll(bar(22), 4, tp(22), 0.25f, 0.9f);
                continue;
            }
            timp(bar(b), tp(b), b == 23 ? 1.0f : 0.8f);
            timp(bar(b) + 2, tp(b), 0.55f);
        }
        timp(bar(20) + 3, tp(20), 0.5f);
        timp(bar(20) + 3.5, tp(20), 0.6f);
        timp(bar(25), 38, 0.45f);
        timp(bar(29), tp(29), 0.3f);
        roll(bar(31), 8, 33, 0.04f, 0.3f);

        // War drums: a section of big low drums. Each hit is two drums a few ms apart.
        auto drum = [&](double beat, float vel, bool big) {
            note(beat, 1, big ? 33 : 40, vel, I_TAIKO, big ? TK_BIG : TK_MID);
            note(beat + 0.012, 1, big ? 34 : 41, vel * 0.7f, I_TAIKO, TK_LAYER);
        };
        auto pattern = [&](int b, std::initializer_list<std::pair<double, float>> hits, float scale) {
            for (auto& h : hits) drum(bar(b) + h.first, h.second * scale, h.second >= 0.7f);
        };
        // Dawn: distant booms, then the drums gather.
        drum(bar(1), 0.5f, true);
        drum(bar(5), 0.55f, true);
        pattern(7, {{0, 0.7f}, {2, 0.7f}}, 0.85f);
        pattern(8, {{0, 0.75f}, {1, 0.6f}, {2, 0.8f}, {3, 0.6f}, {3.5f, 0.65f}}, 1.0f);
        // The road: a marching ostinato.
        for (int b = 9; b <= 16; ++b) pattern(b, {{0, 0.85f}, {1.5f, 0.45f}, {2, 0.75f}, {3.5f, 0.4f}}, 1.0f);
        pattern(16, {{3, 0.55f}, {3.25f, 0.6f}, {3.5f, 0.65f}, {3.75f, 0.75f}}, 1.0f);
        // The land: driving "BOOM . ba-da BOOM . BOOM ba-da".
        for (int b = 17; b <= 21; ++b)
            pattern(b, {{0, 1.0f}, {1.5f, 0.6f}, {1.75f, 0.55f}, {2, 0.9f}, {3, 0.8f}, {3.5f, 0.5f}, {3.75f, 0.6f}}, 1.0f);
        for (int k = 0; k < 16; ++k)  // bar 22: sixteenth-note build into the climax
            drum(bar(22) + k * 0.25, 0.35f + 0.65f * k / 15.0f, k % 4 == 0);
        pattern(23, {{0, 1.0f}, {2, 0.9f}, {3, 0.7f}}, 1.0f);
        pattern(24, {{0, 1.0f}, {1.5f, 0.6f}, {2, 0.9f}, {3, 0.75f}, {3.5f, 0.8f}}, 1.0f);
        // Horizon: fading booms.
        drum(bar(25), 0.75f, true);
        drum(bar(27), 0.5f, true);
        drum(bar(29), 0.4f, true);
        drum(bar(31), 0.3f, true);

        // Cymbals: a reverse swell into each crash.
        note(bar(7), 8, 0, 0.20f, I_CYM_SWELL, 0);
        note(bar(9), 1, 0, 0.28f, I_CYM_CRASH, 0);
        note(bar(16), 4, 0, 0.45f, I_CYM_SWELL, 0);
        note(bar(17), 1, 0, 0.60f, I_CYM_CRASH, 0);
        note(bar(22), 4, 0, 0.60f, I_CYM_SWELL, 0);
        note(bar(23), 1, 0, 0.85f, I_CYM_CRASH, 0);

        // Merge tied chord tones so sustained notes are not re-attacked every bar.
        std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) {
            if (a.inst != b.inst) return a.inst < b.inst;
            if (a.part != b.part) return a.part < b.part;
            if (a.midi != b.midi) return a.midi < b.midi;
            return a.beat < b.beat;
        });
        std::vector<Ev> merged;
        for (const Ev& e : ev) {
            if (!merged.empty()) {
                Ev& p = merged.back();
                if (e.pad && p.pad && p.inst == e.inst && p.part == e.part && p.midi == e.midi &&
                    std::fabs(p.beat + p.beats - e.beat) < 1e-6) {
                    p.beats += e.beats;
                    p.velEnd = e.velEnd;
                    continue;
                }
            }
            merged.push_back(e);
        }
        ev.swap(merged);
        std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.beat < b.beat; });
    }
};

// ---------------------------------------------------------------- voices

struct StrVoice {
    bool active = false, gate = false;
    uint8_t part = 0;
    float inc[5] = {}, ph[5] = {};
    float env = 0, vel = 0, vel0 = 0, vel1 = 0, atkK = 0, relK = 0, g = 0.1f, gl = 0.7f, gr = 0.7f;
    float vibP = 0, vib = 0;
    float sub = 0, subInc = 0, subAmt = 0;  // pure fundamental under cellos and basses
    int64_t start = 0, len = 1, off = 0;
    SVF f;
};

struct HornVoice {
    bool active = false, gate = false;
    uint8_t part = 0;
    float inc = 0, p1 = 0, p2 = 0, p3 = 0;
    float env = 0, vel = 0, vel0 = 0, vel1 = 0, atkK = 0, relK = 0, g = 0.1f, gl = 0.7f, gr = 0.7f;
    float scoop = 0, vibP = 0;
    int64_t start = 0, len = 1, off = 0;
    SVF f1, f2;
};

struct Timp {
    bool active = false;
    float f = 70, p1 = 0, p2 = 0, p3 = 0, pe = 0, a1 = 0, a2 = 0, a3 = 0, nz = 0, na = 0;
};

// Big low drum: a sine whose pitch drops fast after the strike, an inharmonic overtone, and a
// short noise "slap" from the stick.
struct Taiko {
    bool active = false;
    float f = 55, p = 0, p2 = 0, pe = 0, amp = 0, amp2 = 0, slap = 0, nz = 0, gl = 0.7f, gr = 0.7f, decay = 0.9999f;
};

struct HP1 {  // one-pole high-pass
    float y = 0, x = 0;
    float run(float in, float a) {
        y = a * (y + in - x);
        x = in;
        return y;
    }
};

struct SEv {  // event in samples
    int64_t start, len;
    float midi, vel, velEnd;
    uint8_t inst, part;
};

}  // namespace

struct TitleTheme {
    static constexpr int NSTR = 28, NHORN = 10, NHARP = 12, NTIMP = 4, NTAIKO = 8;

    int sr = 44100;
    float inv = 1.0f / 44100;
    Rng rng;
    std::vector<SEv> ev;
    size_t next = 0;
    int64_t pos = 0, length = 1, now = 0;

    StrVoice str[NSTR];
    HornVoice horn[NHORN];
    Pluck harp[NHARP];
    Timp timp[NTIMP];
    Taiko taiko[NTAIKO];
    int nextHarp = 0, nextTimp = 0, nextTaiko = 0;
    float tkPitch, tkDecayBig, tkDecayMid, tkAmp2, tkSlap;
    float compEnv = 0, compGain = 1, compAtk, compRel;

    float cymAmp = 0, swellVel = 0;
    bool swellOn = false;
    int64_t swellStart = 0, swellLen = 1;
    HP1 cl1, cl2, cr1, cr2;

    Reverb rev;
    std::vector<float> pre;
    int preIdx = 0;

    float vibK32, scoopDecay, peDecay, d1, d2, d3, dn, cymDecay, hpA;

    void init(int sampleRate) {
        sr = sampleRate;
        inv = 1.0f / sr;
        rng.s = 0x51A7E0F7u;
        vibK32 = 1.0f - decay_coef(0.6f, sr / 32);
        scoopDecay = decay_coef(0.045f, sr);
        peDecay = decay_coef(0.03f, sr);
        d1 = decay_coef(1.6f, sr);
        tkPitch = decay_coef(0.055f, sr);
        tkDecayBig = decay_coef(0.55f, sr);
        tkDecayMid = decay_coef(0.30f, sr);
        tkAmp2 = decay_coef(0.09f, sr);
        tkSlap = decay_coef(0.012f, sr);
        compAtk = 1.0f - decay_coef(0.004f, sr);
        compRel = 1.0f - decay_coef(0.25f, sr);
        d2 = decay_coef(0.5f, sr);
        d3 = decay_coef(0.28f, sr);
        dn = decay_coef(0.02f, sr);
        cymDecay = decay_coef(1.8f, sr);
        hpA = 1.0f / (1.0f + 2.0f * PI_F * 4000.0f / sr);
        rev.init(sr, 0.89f, 0.30f);
        pre.assign((size_t)(0.027f * sr), 0.0f);

        ScoreBuilder sb;
        sb.build();
        const double spb = 60.0 / BPM * sr;
        for (const Ev& e : sb.ev)
            ev.push_back({(int64_t)(e.beat * spb), std::max<int64_t>(1, (int64_t)(e.beats * spb)), e.midi, e.vel,
                          e.velEnd, e.inst, e.part});
        length = (int64_t)(32 * 4 * spb);
    }

    template <class V>
    V* alloc(V* pool, int n) {  // free voice, else the quietest released one, else the quietest
        V* best = nullptr;
        for (int i = 0; i < n; ++i)
            if (!pool[i].active) return &pool[i];
        for (int i = 0; i < n; ++i)
            if (!pool[i].gate && (!best || pool[i].env < best->env)) best = &pool[i];
        if (best) return best;
        for (int i = 0; i < n; ++i)
            if (!best || pool[i].env < best->env) best = &pool[i];
        return best;
    }

    void trigger(const SEv& e) {
        switch (e.inst) {
            case I_STR: {
                StrVoice* v = alloc(str, NSTR);
                const PartInfo& p = PARTS[e.part];
                if (!v->active) v->env = 0;
                v->active = v->gate = true;
                v->part = e.part;
                const float f = midi_hz(e.midi);
                static const float DET[5] = {-6, -3, 0, 3, 6};  // cents: an ensemble, not one player
                for (int k = 0; k < 5; ++k) {
                    v->inc[k] = f * std::exp2(DET[k] / 1200.0f) * inv;
                    v->ph[k] = rng.f();
                }
                v->subInc = f * inv;
                v->subAmt = e.part == CBASS ? 0.9f : e.part == CELLO ? 0.5f : 0.0f;
                v->vel = v->vel0 = e.vel;
                v->vel1 = e.velEnd;
                v->atkK = 1.0f - decay_coef(p.atk, sr);
                v->relK = 1.0f - decay_coef(p.rel, sr);
                v->vibP = rng.f();
                v->vib = 0;
                v->start = now;
                v->len = e.len;
                v->off = now + e.len;
                pan_gains(std::clamp(p.pan + rng.range(-0.1f, 0.1f), -1.0f, 1.0f), v->gl, v->gr);
                break;
            }
            case I_HORN: {
                HornVoice* v = alloc(horn, NHORN);
                const PartInfo& p = PARTS[e.part];
                if (!v->active) v->env = 0;
                v->active = v->gate = true;
                v->part = e.part;
                v->inc = midi_hz(e.midi) * inv;
                v->vel = v->vel0 = e.vel;
                v->vel1 = e.velEnd;
                v->atkK = 1.0f - decay_coef(p.atk, sr);
                v->relK = 1.0f - decay_coef(p.rel, sr);
                v->scoop = 1;
                v->vibP = rng.f();
                v->start = now;
                v->len = e.len;
                v->off = now + e.len;
                pan_gains(p.pan, v->gl, v->gr);
                break;
            }
            case I_HARP: {
                float pan = std::clamp((e.midi - 74.0f) / 24.0f, -0.5f, 0.5f) - 0.25f;
                harp[nextHarp].trigger(rng, sr, e.midi, 0.20f * e.vel, 2.6f, 0.62f, 0.55f, pan);
                nextHarp = (nextHarp + 1) % NHARP;
                break;
            }
            case I_TIMP: {
                Timp& t = timp[nextTimp];
                nextTimp = (nextTimp + 1) % NTIMP;
                t.active = true;
                t.f = midi_hz(e.midi);
                t.pe = 1;
                t.a1 = std::min(1.2f, t.a1 * 0.6f + e.vel);  // phases keep running: no clicks in rolls
                t.a2 = std::min(1.2f, t.a2 * 0.6f + e.vel);
                t.a3 = std::min(1.2f, t.a3 * 0.6f + e.vel);
                t.na = e.vel;
                break;
            }
            case I_TAIKO: {
                Taiko& t = taiko[nextTaiko];
                nextTaiko = (nextTaiko + 1) % NTAIKO;
                t.active = true;
                t.f = midi_hz(e.midi);
                t.pe = 1;
                t.amp = std::min(1.3f, t.amp * 0.5f + e.vel);
                t.amp2 = e.vel;
                t.slap = e.vel;
                t.decay = e.part == TK_MID ? tkDecayMid : tkDecayBig;
                float pan = e.part == TK_LAYER ? rng.range(-0.35f, 0.35f) : e.part == TK_MID ? -0.15f : 0.0f;
                pan_gains(pan, t.gl, t.gr);
                break;
            }
            case I_CYM_SWELL:
                swellOn = true;
                swellStart = now;
                swellLen = e.len;
                swellVel = e.vel;
                break;
            case I_CYM_CRASH:
                swellOn = false;
                cymAmp = std::max(cymAmp, e.vel);
                break;
        }
    }

    void control() {  // every 32 samples
        while (next < ev.size() && ev[next].start <= pos) trigger(ev[next++]);
        for (auto& v : str) {
            if (!v.active) continue;
            float x = std::clamp((float)(now - v.start) / (float)v.len, 0.0f, 1.0f);
            v.vel = v.vel0 + (v.vel1 - v.vel0) * x;
            v.vibP += 32.0f * 4.8f * inv;
            wrap(v.vibP);
            v.vib += (1.0f - v.vib) * vibK32;
            float fc = PARTS[v.part].cutoff * (0.45f + 0.55f * v.vel) * (0.75f + 0.25f * v.env);
            v.g = svf_g(fc, sr);
        }
        for (auto& v : horn) {
            if (!v.active) continue;
            float x = std::clamp((float)(now - v.start) / (float)v.len, 0.0f, 1.0f);
            v.vel = v.vel0 + (v.vel1 - v.vel0) * x;
            v.vibP += 32.0f * 4.8f * inv;
            wrap(v.vibP);
            // Brass gets brighter as it gets louder.
            float fc = 220.0f + PARTS[v.part].cutoff * v.vel * v.env * std::sqrt(v.env);
            v.g = svf_g(fc, sr);
        }
    }

    void render(float* out, int frames) {
        for (int n = 0; n < frames; ++n) {
            if ((now & 31) == 0) control();
            float L = 0, R = 0, send = 0;

            for (auto& v : str) {
                if (!v.active) continue;
                if (v.gate && now >= v.off) v.gate = false;
                v.env += ((v.gate ? 1.0f : 0.0f) - v.env) * (v.gate ? v.atkK : v.relK);
                if (!v.gate && v.env < 1e-4f) {
                    v.active = false;
                    continue;
                }
                const float fm = 1.0f + 0.0017f * v.vib * fsin(v.vibP);
                float s = 0;
                for (int k = 0; k < 5; ++k) {
                    float d = v.inc[k] * fm;
                    s += saw(v.ph[k], d);
                    v.ph[k] += d;
                    wrap(v.ph[k]);
                }
                s = v.f.run(s * 0.2f, v.g, 1.25f);
                if (v.subAmt > 0) {
                    v.sub += v.subInc * fm;
                    wrap(v.sub);
                    s += v.subAmt * fsin(v.sub);
                }
                s *= v.env * v.vel * PARTS[v.part].gain;
                L += s * v.gl;
                R += s * v.gr;
                send += s;
            }

            for (auto& v : horn) {
                if (!v.active) continue;
                if (v.gate && now >= v.off) v.gate = false;
                v.env += ((v.gate ? 1.0f : 0.0f) - v.env) * (v.gate ? v.atkK : v.relK);
                if (!v.gate && v.env < 1e-4f) {
                    v.active = false;
                    continue;
                }
                v.scoop *= scoopDecay;
                const float fm = (1.0f - 0.02f * v.scoop) * (1.0f + 0.0012f * fsin(v.vibP));
                const float d1_ = v.inc * 1.0029f * fm, d2_ = v.inc * 0.9971f * fm;
                float s = saw(v.p1, d1_) + saw(v.p2, d2_) + 0.6f * fsin(v.p3);
                v.p1 += d1_;
                wrap(v.p1);
                v.p2 += d2_;
                wrap(v.p2);
                v.p3 += v.inc * fm;
                wrap(v.p3);
                s = v.f2.run(v.f1.run(s * 0.4f, v.g, 1.0f), v.g, 1.3f) * v.env * v.vel * PARTS[v.part].gain;
                L += s * v.gl;
                R += s * v.gr;
                send += s * 1.2f;
            }

            for (auto& v : harp) {
                if (!v.active) continue;
                float s = v.run();
                L += s * v.gl;
                R += s * v.gr;
                send += s * 0.8f;
            }

            for (auto& t : timp) {
                if (!t.active) continue;
                t.pe *= peDecay;
                const float inc = t.f * (1.0f + 0.03f * t.pe) * inv;
                t.p1 += inc;
                wrap(t.p1);
                t.p2 += inc * 1.504f;
                wrap(t.p2);
                t.p3 += inc * 1.98f;
                wrap(t.p3);
                t.a1 *= d1;
                t.a2 *= d2;
                t.a3 *= d3;
                t.na *= dn;
                t.nz += (rng.sf() - t.nz) * 0.12f;
                float s = (fsin(t.p1) * t.a1 + 0.5f * fsin(t.p2) * t.a2 + 0.3f * fsin(t.p3) * t.a3 + t.nz * t.na * 1.5f) * 0.9f;
                if (t.a1 < 1e-4f) t.active = false;
                L += s * 0.66f;
                R += s * 0.75f;
                send += s * 0.7f;
            }

            for (auto& t : taiko) {
                if (!t.active) continue;
                t.pe *= tkPitch;
                const float inc = t.f * (1.0f + 1.1f * t.pe) * inv;  // ~2x pitch at the strike, falling fast
                t.p += inc;
                wrap(t.p);
                t.p2 += inc * 2.31f;
                wrap(t.p2);
                t.amp *= t.decay;
                t.amp2 *= tkAmp2;
                t.slap *= tkSlap;
                t.nz += (rng.sf() - t.nz) * 0.25f;
                float s = (fsin(t.p) * t.amp + 0.45f * fsin(t.p2) * t.amp2 + t.nz * t.slap * 0.9f) * 0.75f;
                if (t.amp < 1e-4f) t.active = false;
                L += s * t.gl;
                R += s * t.gr;
                send += s * 0.9f;  // big hall boom
            }

            float cym = cymAmp;
            cymAmp *= cymDecay;
            if (swellOn) {
                float x = (float)(now - swellStart) / (float)swellLen;
                if (x >= 1.0f)
                    swellOn = false;
                else
                    cym += swellVel * x * x * x;
            }
            if (cym > 1e-5f) {
                float nl = cl2.run(cl1.run(rng.sf(), hpA), hpA), nr = cr2.run(cr1.run(rng.sf(), hpA), hpA);
                float a = cym * 0.12f;
                L += nl * a;
                R += nr * a;
                send += (nl + nr) * a * 0.5f;
            }

            // Hall: 27 ms pre-delay keeps the attacks clear, then a long Freeverb tail.
            float delayed = pre[preIdx];
            pre[preIdx] = send;
            if (++preIdx == (int)pre.size()) preIdx = 0;
            float wl, wr;
            rev.run(delayed, wl, wr);
            float oL = (L + wl * 0.55f) * MASTER, oR = (R + wr * 0.55f) * MASTER;

            // Bus compressor (3:1 above 0.32): lets the drums hit hard without clipping and
            // glues the orchestra together.
            float peak = std::max(std::fabs(oL), std::fabs(oR));
            compEnv += (peak - compEnv) * (peak > compEnv ? compAtk : compRel);
            const float thr = 0.32f, ratio = 3.0f;
            float want = compEnv > thr ? (thr + (compEnv - thr) / ratio) / compEnv : 1.0f;
            compGain += (want - compGain) * (want < compGain ? compAtk : compRel);
            out[2 * n] = oL * compGain;
            out[2 * n + 1] = oR * compGain;

            ++now;
            if (++pos >= length) {  // loop: voices keep ringing across the seam
                pos = 0;
                next = 0;
            }
        }
    }
};

TitleTheme* title_theme_create(int sampleRate) {
    TitleTheme* t = new TitleTheme;
    t->init(sampleRate);
    return t;
}

void title_theme_destroy(TitleTheme* t) { delete t; }

void title_theme_render(TitleTheme* t, float* out, int frames) { t->render(out, frames); }
