// Meowcorder core: an audio recorder and editor engine. Pure C++17, no JUCE.
// Audio buffer, WAV in and out, recorder with pre-roll, edit operations on a selection, undo, repeat last operation,
// peak overview, spectrogram and transient detection. Everything here is offline and deterministic.
#pragma once
#include "MeowOps.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace mc
{
constexpr float kPi = 3.14159265358979f;
inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToLin (float db) { return std::pow (10.0f, db / 20.0f); }
inline float linToDb (float x) { return 20.0f * std::log10 (std::max (1e-9f, x)); }

struct Rng
{
    uint32_t s = 2463534242u;
    float next01() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
    float bi() { return next01() * 2.0f - 1.0f; }
};

// ---------- the sound ----------
struct Audio
{
    std::vector<float> ch[2];
    double sr = 48000.0;
    size_t frames() const { return ch[0].size(); }
    void resize (size_t n) { ch[0].assign (n, 0.f); ch[1].assign (n, 0.f); }
    void insertSilence (size_t at, size_t n)
    {
        at = std::min (at, frames());
        for (auto& c : ch) c.insert (c.begin() + (std::ptrdiff_t) at, n, 0.f);
    }
    void erase (size_t a, size_t b)
    {
        b = std::min (b, frames()); a = std::min (a, b);
        for (auto& c : ch) c.erase (c.begin() + (std::ptrdiff_t) a, c.begin() + (std::ptrdiff_t) b);
    }
    Audio slice (size_t a, size_t b) const
    {
        b = std::min (b, frames()); a = std::min (a, b);
        Audio o; o.sr = sr; for (int c = 0; c < 2; ++c) o.ch[c].assign (ch[c].begin() + (std::ptrdiff_t) a, ch[c].begin() + (std::ptrdiff_t) b);
        return o;
    }
    float peak (size_t a, size_t b) const
    {
        float m = 0; b = std::min (b, frames());
        for (int c = 0; c < 2; ++c) for (size_t i = a; i < b; ++i) m = std::max (m, std::fabs (ch[c][i]));
        return m;
    }
};

// ---------- small DSP blocks (same maths as the other Studio 87 plugins) ----------
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void norm (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0); }
    void peak (double sr, double f, double gDb, double q)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
        norm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double sr, double f, double gDb)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), t = 2 * std::sqrt (A) * al;
        norm (A * ((A + 1) - (A - 1) * c + t), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - t),
              (A + 1) + (A - 1) * c + t, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - t);
    }
    void highShelf (double sr, double f, double gDb)
    {
        const double A = std::pow (10.0, gDb / 40.0), w = 2 * kPi * f / sr, c = std::cos (w), s = std::sin (w);
        const double al = s / 2 * std::sqrt (2.0), t = 2 * std::sqrt (A) * al;
        norm (A * ((A + 1) + (A - 1) * c + t), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - t),
              (A + 1) - (A - 1) * c + t, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - t);
    }
    float tick (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

struct Svf
{
    float g = 0.1f, k = 1.f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0, lp = 0, bp = 0, hp = 0;
    void set (double sr, double f, double q)
    { f = std::min (f, sr * 0.45); g = (float) std::tan (kPi * f / sr); k = (float) (1.0 / q); a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void tick (float x)
    { const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3; ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2; bp = v1; lp = v2; hp = x - k * v1 - v2; }
    void reset() { ic1 = ic2 = 0; }
};

// PurrOne colour stages: Drive (symmetric clip), Transistor (asymmetric, even harmonics), Fuzz (lopsided, nasty above 80 percent).
struct Colour
{
    static float smoothstep01 (float t) { t = t < 0 ? 0 : (t > 1 ? 1 : t); return t * t * (3 - 2 * t); }
    static float asymTanh (float u, float nl) { return u >= 0 ? std::tanh (u) : nl * std::tanh (u / nl); }
    static float shaper (float x, float drive, float xs, float fuzz)
    {
        const float dn = smoothstep01 ((drive - 0.8f) * 5.0f), xn = smoothstep01 ((xs - 0.8f) * 5.0f), fn = smoothstep01 ((fuzz - 0.8f) * 5.0f);
        float y = x;
        if (drive > 0.001f)
        {
            y = std::tanh (x * (1.0f + drive * 5.0f + dn * 30.0f));
            if (dn > 0.0f) y += dn * (std::tanh (y * (2.0f + 10.0f * dn)) - y);
        }
        if (xs > 0.001f)
        {
            const float nl = std::max (0.2f, 1.0f - 0.3f * xs - 0.25f * xn);
            const float u = y * (1.0f + xs * 5.0f + xn * 30.0f);
            y = asymTanh (u, nl);
            y += (0.3f * xs + 0.25f * xn) * y * y;
            if (xn > 0.0f) { const float y2 = asymTanh (y * (2.0f + 10.0f * xn) + 0.15f * xn, nl); y += xn * (y2 - y); }
        }
        if (fuzz > 0.001f)
        {
            const float fz = 1.0f + fuzz * 14.0f + fn * 70.0f, bf = 0.5f * fuzz;
            y = std::tanh (y * fz + bf) - std::tanh (bf);
            if (fn > 0.0f)
            {
                const float r = std::sqrt (y * y + 0.02f) - 0.1414f;
                y += fn * 0.7f * (r - 0.3f);
                y = std::tanh (y * (1.0f + 0.8f * fn));
            }
        }
        return y;
    }
    // Gain that keeps the level about the same as the clean path, so colour adds grit and not volume.
    static float makeup (float drive, float xs, float fuzz, float ref = 0.35f)
    {
        double a = 0, b = 0;
        for (int i = 0; i < 64; ++i)
        {
            const float x = ref * std::sin (6.2831853f * (float) i / 64.0f);
            const float y1 = shaper (x, drive, xs, fuzz);
            a += (double) x * x; b += (double) y1 * y1;
        }
        const float m = b > 1e-9 ? (float) std::sqrt (a / b) : 1.0f;
        return clampf (m, 0.25f, 4.0f);
    }
};

// ---------- WAV ----------
inline void put16 (std::vector<uint8_t>& o, uint32_t v) { o.push_back ((uint8_t) (v & 255)); o.push_back ((uint8_t) ((v >> 8) & 255)); }
inline void put32 (std::vector<uint8_t>& o, uint32_t v) { put16 (o, v & 0xffff); put16 (o, v >> 16); }
inline void putTag (std::vector<uint8_t>& o, const char* t) { for (int i = 0; i < 4; ++i) o.push_back ((uint8_t) t[i]); }

// bits: 16, 24 (integer) or 32 (float). Always stereo.
inline std::vector<uint8_t> encodeWav (const Audio& a, int bits, bool dither = false)
{
    uint32_t dseed = 0x9e3779b9u; auto rnd = [&dseed] { dseed = dseed * 1664525u + 1013904223u; return (float) (dseed >> 8) / 16777216.f; };   // 0..1, for TPDF dither of 16 bit files
    const bool flt = bits == 32; const int bps = bits / 8; const uint32_t n = (uint32_t) a.frames(), dataBytes = n * 2 * (uint32_t) bps;
    std::vector<uint8_t> o; o.reserve (44 + dataBytes);
    putTag (o, "RIFF"); put32 (o, 36 + dataBytes); putTag (o, "WAVE"); putTag (o, "fmt "); put32 (o, 16);
    put16 (o, flt ? 3 : 1); put16 (o, 2); put32 (o, (uint32_t) a.sr); put32 (o, (uint32_t) a.sr * 2 * (uint32_t) bps); put16 (o, (uint32_t) (2 * bps)); put16 (o, (uint32_t) bits);
    putTag (o, "data"); put32 (o, dataBytes);
    for (uint32_t i = 0; i < n; ++i)
        for (int c = 0; c < 2; ++c)
        {
            const float x = clampf (a.ch[c][i], -1.0f, 1.0f);
            if (flt) { uint32_t u; std::memcpy (&u, &x, 4); put32 (o, u); }
            else if (bits == 16) { const float d = dither ? (rnd() - rnd()) : 0.f; const int v = std::max (-32768, std::min (32767, (int) std::lrintf (x * 32767.0f + d))); put16 (o, (uint32_t) (v & 0xffff)); }
            else { const int v = (int) std::lrintf (x * 8388607.0f); o.push_back ((uint8_t) (v & 255)); o.push_back ((uint8_t) ((v >> 8) & 255)); o.push_back ((uint8_t) ((v >> 16) & 255)); }
        }
    return o;
}

// Reads PCM 8/16/24/32 bit and float 32/64 bit WAV, mono or more (first two channels kept). Returns false if it cannot.
inline bool decodeWav (const uint8_t* d, size_t n, Audio& out)
{
    auto r16 = [&] (size_t p) { return (uint32_t) d[p] | ((uint32_t) d[p + 1] << 8); };
    auto r32 = [&] (size_t p) { return r16 (p) | (r16 (p + 2) << 16); };
    if (n < 12 || std::memcmp (d, "RIFF", 4) || std::memcmp (d + 8, "WAVE", 4)) return false;
    uint32_t fmt = 0, chans = 0, rate = 0, bits = 0; size_t dataPos = 0, dataLen = 0; size_t p = 12;
    while (p + 8 <= n)
    {
        const uint32_t sz = r32 (p + 4); const size_t body = p + 8;
        if (!std::memcmp (d + p, "fmt ", 4) && sz >= 16 && body + 16 <= n)
        {
            fmt = r16 (body); chans = r16 (body + 2); rate = r32 (body + 4); bits = r16 (body + 14);
            if (fmt == 0xFFFE && sz >= 26 && body + 26 <= n) fmt = r16 (body + 24);
        }
        else if (!std::memcmp (d + p, "data", 4)) { dataPos = body; dataLen = std::min<size_t> (sz, n - body); break; }
        p = body + sz + (sz & 1);
    }
    if (!dataPos || !chans || !rate || (fmt != 1 && fmt != 3)) return false;
    const size_t bps = bits / 8; if (bps == 0 || (fmt == 1 && bits != 8 && bits != 16 && bits != 24 && bits != 32) || (fmt == 3 && bits != 32 && bits != 64)) return false;
    const size_t frames = dataLen / (bps * chans);
    out.sr = rate; out.resize (frames);
    for (size_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < std::min<uint32_t> (chans, 2); ++c)
        {
            const uint8_t* q = d + dataPos + (i * chans + c) * bps; float v = 0;
            if (fmt == 3 && bits == 32) { uint32_t u = (uint32_t) q[0] | ((uint32_t) q[1] << 8) | ((uint32_t) q[2] << 16) | ((uint32_t) q[3] << 24); std::memcpy (&v, &u, 4); }
            else if (fmt == 3) { uint64_t u = 0; for (int k = 7; k >= 0; --k) u = (u << 8) | q[k]; double dv; std::memcpy (&dv, &u, 8); v = (float) dv; }
            else if (bits == 8) v = ((float) q[0] - 128.0f) / 128.0f;
            else if (bits == 16) v = (float) (int16_t) (q[0] | (q[1] << 8)) / 32768.0f;
            else if (bits == 24) { int32_t s = (int32_t) (((uint32_t) q[0] << 8) | ((uint32_t) q[1] << 16) | ((uint32_t) q[2] << 24)); v = (float) (s >> 8) / 8388608.0f; }
            else { int32_t s = (int32_t) ((uint32_t) q[0] | ((uint32_t) q[1] << 8) | ((uint32_t) q[2] << 16) | ((uint32_t) q[3] << 24)); v = (float) ((double) s / 2147483648.0); }
            out.ch[c][i] = v;
        }
    if (chans == 1) out.ch[1] = out.ch[0];
    return true;
}

// ---------- analysis ----------
inline void fft (std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (x[i], x[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * 3.14159265358979323846 / (double) len; const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w (1, 0); for (size_t k = 0; k < len / 2; ++k) { const auto u = x[i + k], v = x[i + k + len / 2] * w; x[i + k] = u + v; x[i + k + len / 2] = u - v; w *= wl; } }
    }
}

struct Spectrogram { int bins = 0, frames = 0; std::vector<float> db; float at (int f, int b) const { return db[(size_t) f * (size_t) bins + (size_t) b]; } };

// Magnitude in dBFS: a full-scale sine reads 0 dB at its bin. fftSize must be a power of two.
inline Spectrogram spectrogram (const Audio& a, size_t from, size_t to, int fftSize, int hop)
{
    Spectrogram s; to = std::min (to, a.frames()); from = std::min (from, to); const size_t n = to - from;
    s.bins = fftSize / 2 + 1; s.frames = n <= (size_t) fftSize ? 1 : (int) ((n - (size_t) fftSize) / (size_t) hop) + 1; s.db.assign ((size_t) s.frames * (size_t) s.bins, -120.f);
    std::vector<double> w ((size_t) fftSize); double ws = 0; for (int i = 0; i < fftSize; ++i) { w[(size_t) i] = 0.5 - 0.5 * std::cos (2 * 3.14159265358979323846 * i / fftSize); ws += w[(size_t) i]; }
    std::vector<std::complex<double>> buf ((size_t) fftSize);
    for (int f = 0; f < s.frames; ++f)
    {
        const size_t st = from + (size_t) f * (size_t) hop;
        for (int i = 0; i < fftSize; ++i) { const size_t k = st + (size_t) i; const double m = k < to ? 0.5 * ((double) a.ch[0][k] + (double) a.ch[1][k]) : 0.0; buf[(size_t) i] = m * w[(size_t) i]; }
        fft (buf);
        for (int b = 0; b < s.bins; ++b) { const double mag = std::abs (buf[(size_t) b]) * 2.0 / ws; s.db[(size_t) f * (size_t) s.bins + (size_t) b] = (float) std::max (-120.0, 20.0 * std::log10 (std::max (1e-9, mag))); }
    }
    return s;
}

struct Peaks { std::vector<float> mn, mx; };
// Min and max over both channels for `cols` columns across [from, to).
inline Peaks peakOverview (const Audio& a, size_t from, size_t to, size_t cols)
{
    Peaks p; p.mn.assign (cols, 0.f); p.mx.assign (cols, 0.f); to = std::min (to, a.frames()); if (cols == 0 || to <= from) return p;
    const double per = (double) (to - from) / (double) cols;
    for (size_t c = 0; c < cols; ++c)
    {
        size_t x0 = from + (size_t) (c * per), x1 = from + (size_t) ((c + 1) * per); if (x1 <= x0) x1 = x0 + 1; x1 = std::min (x1, to);
        float lo = 0, hi = 0; for (size_t i = x0; i < x1; ++i) for (int k = 0; k < 2; ++k) { lo = std::min (lo, a.ch[k][i]); hi = std::max (hi, a.ch[k][i]); }
        p.mn[c] = lo; p.mx[c] = hi;
    }
    return p;
}

// Hits: frames where the short-term energy jumps well above its recent average. sens 0..1, higher finds more.
inline std::vector<size_t> detectTransients (const Audio& a, float sens)
{
    std::vector<size_t> out; const size_t hop = 256, frames = a.frames() / hop; if (frames < 4) return out;
    std::vector<float> e (frames);
    for (size_t f = 0; f < frames; ++f) { double s = 0; for (size_t i = 0; i < hop; ++i) { const float x = 0.5f * (a.ch[0][f * hop + i] + a.ch[1][f * hop + i]); s += (double) x * x; } e[f] = (float) std::sqrt (s / (double) hop); }
    const float ratio = 1.4f + 2.2f * (1.0f - clampf (sens, 0.f, 1.f)); const size_t minGap = (size_t) (0.08 * a.sr / (double) hop) + 1; size_t last = 0; bool any = false;
    for (size_t f = 2; f + 1 < frames; ++f)
    {
        float avg = 0; const size_t a0 = f > 24 ? f - 24 : 0; for (size_t k = a0; k < f; ++k) avg += e[k]; avg /= (float) (f - a0);
        const bool onset = e[f] > ratio * avg + 0.01f && e[f] > e[f - 1] && e[f - 1] <= e[f - 2] * 1.5f + 1e-4f;
        if (onset && (!any || f - last >= minGap)) { out.push_back (f * hop); last = f; any = true; }
    }
    return out;
}

// Tempo from the hits: autocorrelation of the onset curve, 60 to 200 bpm, leaning towards the usual 90 to 160. 0 when the sound is too short
// or has no clear pulse. Same algorithm as detectBpm in docs/mockups/engine.js.
inline float detectBpm (const Audio& a)
{
    const size_t hop = 256, F = a.frames() / hop; if (F < 90) return 0.f;
    std::vector<double> e (F, 0.0), fl (F, 0.0);
    for (size_t f = 0; f < F; ++f) { double s = 0; for (size_t i = 0; i < hop; ++i) { const double v = 0.5 * ((double) a.ch[0][f * hop + i] + (double) a.ch[1][f * hop + i]); s += v * v; } e[f] = std::sqrt (s / (double) hop); }
    for (size_t f = 1; f < F; ++f) fl[f] = std::max (0.0, e[f] - e[f - 1]);
    const double fps = a.sr / (double) hop; const size_t lo = (size_t) std::floor (fps * 60.0 / 200.0), hi = std::min ((size_t) std::ceil (fps * 60.0 / 60.0), F >> 1);
    if (hi <= lo + 2 || lo < 2) return 0.f;
    std::vector<double> ac (hi + 2, 0.0);
    for (size_t lag = lo - 1; lag <= hi + 1; ++lag) { double s = 0; for (size_t i = 0; i + lag < F; ++i) s += fl[i] * fl[i + lag]; ac[lag] = s / (double) (F - lag); }
    long best = -1; double bv = 0;
    for (size_t lag = lo; lag <= hi; ++lag)
    {
        const double bpm = 60.0 * fps / (double) lag, w = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.9, 2.0)), v = ac[lag] * w;
        if (v > bv && ac[lag] >= ac[lag - 1] && ac[lag] >= ac[lag + 1]) { bv = v; best = (long) lag; }
    }
    if (best < 0 || bv <= 0) return 0.f;
    double lag = (double) best; const double a0 = ac[(size_t) best - 1], b0 = ac[(size_t) best], c0 = ac[(size_t) best + 1], den = a0 - 2 * b0 + c0;
    if (std::fabs (den) > 1e-20) lag += 0.5 * (a0 - c0) / den;
    return (float) (std::round (600.0 * fps / lag) / 10.0);
}

// ---------- operations ----------
inline void defaultParams (int op, float* p) { for (int i = 0; i < kMaxOpParams; ++i) p[i] = i < kOps[op].nParams ? kOps[op].params[i].def : 0.f; }

namespace detail
{
inline float hermite (const std::vector<float>& d, double pos)
{
    const long n = (long) d.size(); if (n == 0) return 0.f; const long i1 = (long) std::floor (pos); const float f = (float) (pos - (double) i1);
    auto at = [&] (long i) { return d[(size_t) std::max (0L, std::min (n - 1, i))]; };
    const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}
}

// Applies one operation to frames [s, e). Returns the new end of that range (changes only for ops that change length).
inline size_t applyOp (Audio& a, int op, size_t s, size_t e, const float* p)
{
    e = std::min (e, a.frames()); if (s >= e) return e; const double sr = a.sr; const size_t n = e - s;
    switch (op)
    {
        case opGain: { const float g = dbToLin (p[0]); for (auto& c : a.ch) for (size_t i = s; i < e; ++i) c[i] *= g; break; }
        case opNormalize:
        {
            float g = 1.f;
            if (p[1] < 0.5f) { const float pk = a.peak (s, e); if (pk < 1e-9f) break; g = dbToLin (p[0]) / pk; }
            else { double sum = 0; for (auto& c : a.ch) for (size_t i = s; i < e; ++i) sum += (double) c[i] * c[i]; const float rms = (float) std::sqrt (sum / (2.0 * (double) n)); if (rms < 1e-9f) break; g = dbToLin (p[0]) / rms; const float pk = a.peak (s, e); if (pk * g > 1.f) g = 1.f / pk; }
            for (auto& c : a.ch) for (size_t i = s; i < e; ++i) c[i] *= g;
            break;
        }
        case opFadeIn: case opFadeOut:
            for (size_t i = 0; i < n; ++i) { float t = n > 1 ? (float) i / (float) (n - 1) : 1.f; if (op == opFadeOut) t = 1.f - t; const float g = std::pow (t, p[0]); a.ch[0][s + i] *= g; a.ch[1][s + i] *= g; }
            break;
        case opReverse: for (auto& c : a.ch) std::reverse (c.begin() + (std::ptrdiff_t) s, c.begin() + (std::ptrdiff_t) e); break;
        case opInvert: for (auto& c : a.ch) for (size_t i = s; i < e; ++i) c[i] = -c[i]; break;
        case opDcRemove: for (auto& c : a.ch) { double m = 0; for (size_t i = s; i < e; ++i) m += c[i]; const float mean = (float) (m / (double) n); for (size_t i = s; i < e; ++i) c[i] -= mean; } break;
        case opSilence: for (auto& c : a.ch) for (size_t i = s; i < e; ++i) c[i] = 0.f; break;
        case opMono:
            for (size_t i = s; i < e; ++i) { const int m = (int) std::lround (p[0]); const float v = m == 0 ? 0.5f * (a.ch[0][i] + a.ch[1][i]) : (m == 1 ? a.ch[0][i] : a.ch[1][i]); a.ch[0][i] = a.ch[1][i] = v; }
            break;
        case opPan: { const float b = clampf (p[0] * 0.01f, -1.f, 1.f), gl = b > 0 ? 1.f - b : 1.f, gr = b < 0 ? 1.f + b : 1.f; for (size_t i = s; i < e; ++i) { a.ch[0][i] *= gl; a.ch[1][i] *= gr; } break; }
        case opRate:
        {
            const double ratio = std::pow (2.0, ((double) p[0] + (double) p[1] / 100.0) / 12.0); const size_t newN = std::max<size_t> (1, (size_t) std::llround ((double) n / ratio));
            for (auto& c : a.ch)
            {
                std::vector<float> src (c.begin() + (std::ptrdiff_t) s, c.begin() + (std::ptrdiff_t) e);
                if (ratio > 1.0) { Svf f1, f2; const double fc = 0.45 * sr / ratio; f1.set (sr, fc, 0.707); f2.set (sr, fc, 0.707); for (auto& x : src) { f1.tick (x); f2.tick (f1.lp); x = f2.lp; } }
                std::vector<float> dst (newN); for (size_t i = 0; i < newN; ++i) dst[i] = detail::hermite (src, (double) i * ratio);
                c.erase (c.begin() + (std::ptrdiff_t) s, c.begin() + (std::ptrdiff_t) e); c.insert (c.begin() + (std::ptrdiff_t) s, dst.begin(), dst.end());
            }
            return s + newN;
        }
        case opBitcrush:
        {
            const float bits = std::round (clampf (p[0], 1.f, 16.f)), levels = std::pow (2.f, bits - 1.f); const int down = std::max (1, (int) std::lround (p[1])); const bool dith = p[2] >= 0.5f; const float mix = p[3] * 0.01f;
            for (int c = 0; c < 2; ++c)
            {
                Rng rng; float held = 0;
                for (size_t i = 0; i < n; ++i)
                {
                    const float x = a.ch[c][s + i];
                    if (i % (size_t) down == 0) { const float d = dith ? (rng.next01() - rng.next01()) : 0.f; held = std::round (x * levels + d) / levels; }
                    a.ch[c][s + i] = x * (1.f - mix) + held * mix;
                }
            }
            break;
        }
        case opDrive:
        {
            const float d = p[0] * 0.01f, x = p[1] * 0.01f, f = p[2] * 0.01f, mk = Colour::makeup (d, x, f);
            for (int c = 0; c < 2; ++c) { float px = 0, py = 0; for (size_t i = s; i < e; ++i) { const float y = Colour::shaper (a.ch[c][i], d, x, f) * mk, o = y - px + 0.9995f * py; px = y; py = o; a.ch[c][i] = o; } }
            break;
        }
        case opEq:
            for (int c = 0; c < 2; ++c)
            {
                Biquad lo, mid, hi; const bool l = std::fabs (p[0]) > 0.01f, m = std::fabs (p[1]) > 0.01f, h = std::fabs (p[4]) > 0.01f;
                if (l) lo.lowShelf (sr, 120.0, p[0]);
                if (m) mid.peak (sr, p[2], p[1], p[3]);
                if (h) hi.highShelf (sr, 8000.0, p[4]);
                for (size_t i = s; i < e; ++i) { float y = a.ch[c][i]; if (l) y = lo.tick (y); if (m) y = mid.tick (y); if (h) y = hi.tick (y); a.ch[c][i] = y; }
            }
            break;
        case opFilter:
            for (int c = 0; c < 2; ++c)
            {
                Svf f; f.set (sr, p[1], p[2]); const int t = (int) std::lround (p[0]);
                for (size_t i = s; i < e; ++i) { f.tick (a.ch[c][i]); a.ch[c][i] = t == 0 ? f.lp : (t == 1 ? f.hp : f.bp * f.k); }
            }
            break;
        case opDelay:
        {
            const size_t tail = (size_t) std::llround ((double) p[3] * sr); if (tail) { a.insertSilence (e, tail); e += tail; }
            const size_t d = std::max<size_t> (1, (size_t) std::llround ((double) p[0] * sr / 1000.0)); const float fb = p[1] * 0.01f, mix = p[2] * 0.01f;
            for (int c = 0; c < 2; ++c) { std::vector<float> buf (d, 0.f); size_t w = 0; for (size_t i = s; i < e; ++i) { const float in = a.ch[c][i], y = buf[w]; buf[w] = in + y * fb; a.ch[c][i] = in + y * mix; if (++w >= d) w = 0; } }
            return e;
        }
        case opChorus:
        {
            const double base = 0.015 * sr, depth = (double) p[1] * 0.001 * sr; const float mix = p[2] * 0.01f; const size_t L = (size_t) (0.05 * sr) + 8;
            for (int c = 0; c < 2; ++c)
            {
                std::vector<float> buf (L, 0.f); size_t w = 0; const double ph0 = c ? 0.25 : 0.0;
                for (size_t i = 0; i < n; ++i)
                {
                    const float in = a.ch[c][s + i]; buf[w] = in;
                    const double dl = base + depth * std::sin (2.0 * 3.14159265358979323846 * ((double) p[0] * (double) i / sr + ph0));
                    double rp = (double) w - dl; while (rp < 0) rp += (double) L; const size_t i0 = (size_t) rp % L, i1 = (i0 + 1) % L; const float fr = (float) (rp - std::floor (rp)), wet = buf[i0] + (buf[i1] - buf[i0]) * fr;
                    a.ch[c][s + i] = in * (1.f - mix) + wet * mix; if (++w >= L) w = 0;
                }
            }
            break;
        }
        case opPhaser:
        {
            int stages = (int) std::lround (p[3]); stages = std::max (2, std::min (12, stages & ~1)); const float depth = p[1] * 0.01f, fb = p[2] * 0.01f, mix = p[4] * 0.01f;
            for (int c = 0; c < 2; ++c)
            {
                float z[12] = { 0 }; float last = 0; const double ph0 = c ? 0.25 : 0.0;
                for (size_t i = 0; i < n; ++i)
                {
                    const double lfo = 0.5 + 0.5 * std::sin (2.0 * 3.14159265358979323846 * ((double) p[0] * (double) i / sr + ph0));
                    const double f = 200.0 * std::pow (20.0, (double) depth * lfo), t = std::tan (3.14159265358979323846 * std::min (f, sr * 0.45) / sr), co = (float) ((t - 1.0) / (t + 1.0)) * 1.0;
                    const float cf = (float) co, in = a.ch[c][s + i]; float x = in + fb * last;
                    for (int k = 0; k < stages; ++k) { const float y = -cf * x + z[k]; z[k] = x + cf * y; x = y; }
                    last = x; a.ch[c][s + i] = in * (1.f - mix) + x * mix;
                }
            }
            break;
        }
        case opReverb:
        {
            const size_t tail = (size_t) std::llround ((double) p[3] * sr); if (tail) { a.insertSilence (e, tail); e += tail; }
            static const int combT[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, apT[4] = { 556, 441, 341, 225 };
            const double sc = sr / 44100.0; const float size = p[0] * 0.01f, fbk = 0.7f + 0.28f * size, damp = 0.4f * p[1] * 0.01f, mix = p[2] * 0.01f;
            struct Comb { std::vector<float> b; size_t i = 0; float st = 0; };
            struct Ap { std::vector<float> b; size_t i = 0; };
            // keep an untouched mono input and the dry sound, then render each channel
            std::vector<float> mono (e - s); for (size_t i = s; i < e; ++i) mono[i - s] = (a.ch[0][i] + a.ch[1][i]) * 0.015f;
            std::vector<float> dryL (a.ch[0].begin() + (std::ptrdiff_t) s, a.ch[0].begin() + (std::ptrdiff_t) e), dryR (a.ch[1].begin() + (std::ptrdiff_t) s, a.ch[1].begin() + (std::ptrdiff_t) e);
            for (int c = 0; c < 2; ++c)
            {
                Comb cb[8]; Ap ap[4]; const int spread = c ? 23 : 0;
                for (int k = 0; k < 8; ++k) cb[k].b.assign ((size_t) std::max (8.0, std::round ((combT[k] + spread) * sc)), 0.f);
                for (int k = 0; k < 4; ++k) ap[k].b.assign ((size_t) std::max (8.0, std::round ((apT[k] + spread) * sc)), 0.f);
                for (size_t i = 0; i < mono.size(); ++i)
                {
                    float o = 0;
                    for (int k = 0; k < 8; ++k) { Comb& q = cb[k]; const float y = q.b[q.i]; q.st = y * (1.f - damp) + q.st * damp; q.b[q.i] = mono[i] + q.st * fbk; if (++q.i >= q.b.size()) q.i = 0; o += y; }
                    for (int k = 0; k < 4; ++k) { Ap& q = ap[k]; const float bo = q.b[q.i]; const float y = -o + bo; q.b[q.i] = o + bo * 0.5f; if (++q.i >= q.b.size()) q.i = 0; o = y; }
                    const float dry = c ? dryR[i] : dryL[i];
                    a.ch[c][s + i] = dry * (1.f - mix) + o * 3.0f * mix;
                }
            }
            return e;
        }
        case opCompressor:
        {
            const float thr = p[0], ratio = p[1], makeup = p[4], knob = 6.0f; const float ca = 1.f - std::exp (-1.f / (std::max (0.1f, p[2]) * 0.001f * (float) sr)), cr = 1.f - std::exp (-1.f / (std::max (1.f, p[3]) * 0.001f * (float) sr)); float gr = 0;
            for (size_t i = s; i < e; ++i)
            {
                const float lv = linToDb (std::max (std::fabs (a.ch[0][i]), std::fabs (a.ch[1][i]))), over = lv - thr; float target = 0;
                if (2.f * over > knob) target = (1.f / ratio - 1.f) * over; else if (2.f * std::fabs (over) <= knob) target = (1.f / ratio - 1.f) * (over + knob * 0.5f) * (over + knob * 0.5f) / (2.f * knob);
                gr += (target - gr) * (target < gr ? ca : cr); const float g = dbToLin (gr + makeup); a.ch[0][i] *= g; a.ch[1][i] *= g;
            }
            break;
        }
        case opLimiter:
        {
            const float ceilL = dbToLin (p[0]); const size_t W = std::max<size_t> (1, (size_t) std::llround (0.002 * sr)); const float rc = 1.f - std::exp (-1.f / (std::max (1.f, p[1]) * 0.001f * (float) sr));
            std::vector<float> g (n), hm (n); for (size_t i = 0; i < n; ++i) { const float m = std::max (std::fabs (a.ch[0][s + i]), std::fabs (a.ch[1][s + i])); g[i] = m > ceilL ? ceilL / m : 1.f; }
            for (size_t i = 0; i < n; ++i) { float m = 1.f; const size_t hi = std::min (n - 1, i + W); for (size_t j = i; j <= hi; ++j) m = std::min (m, g[j]); hm[i] = m; }
            float r = 1.f;
            for (size_t i = 0; i < n; ++i)
            {
                // moving average of hm over [i-W, i]; before the start the first value is repeated
                double sum = 0; for (size_t k = 0; k <= W; ++k) { const long idx = (long) i - (long) k; sum += hm[(size_t) std::max (0L, idx)]; }
                const float ma = (float) (sum / (double) (W + 1)); r = std::min (ma, r + (1.f - r) * rc);
                a.ch[0][s + i] *= r; a.ch[1][s + i] *= r;
            }
            break;
        }
        case opGate:
        {
            const float thr = dbToLin (p[0]), range = dbToLin (p[4]); const float ca = 1.f - std::exp (-1.f / (std::max (0.1f, p[1]) * 0.001f * (float) sr)), cr = 1.f - std::exp (-1.f / (std::max (1.f, p[3]) * 0.001f * (float) sr));
            const long holdN = (long) std::llround ((double) p[2] * 0.001 * sr); long hold = 0; float g = range;
            for (size_t i = s; i < e; ++i)
            {
                const float det = std::max (std::fabs (a.ch[0][i]), std::fabs (a.ch[1][i])); bool open = false;
                if (det >= thr) { hold = holdN; open = true; } else if (hold > 0) { --hold; open = true; }
                const float t = open ? 1.f : range; g += (t - g) * (t > g ? ca : cr); a.ch[0][i] *= g; a.ch[1][i] *= g;
            }
            break;
        }
        case opTrimSilence:
        {
            const float thr = dbToLin (p[0]); size_t first = e, last = s; bool any = false;
            for (size_t i = s; i < e; ++i) if (std::max (std::fabs (a.ch[0][i]), std::fabs (a.ch[1][i])) >= thr) { if (!any) first = i; last = i; any = true; }
            if (!any) break;
            a.erase (last + 1, e); a.erase (s, first); return s + (last - first + 1);
        }
        case opLoopXfade:
        {
            const size_t xf = std::min<size_t> ((size_t) std::llround ((double) p[0] * 0.001 * sr), n / 2); if (xf < 1) break;
            for (int c = 0; c < 2; ++c)
            {
                for (size_t k = 0; k < xf; ++k) { const float t = ((float) k + 0.5f) / (float) xf, wi = std::sin (t * kPi * 0.5f), wo = std::cos (t * kPi * 0.5f); a.ch[c][s + k] = a.ch[c][s + k] * wi + a.ch[c][e - xf + k] * wo; }
            }
            a.erase (e - xf, e); return e - xf;
        }
        default: break;
    }
    return e;
}

// Same, with a dry/wet mix (0..1). Operations that change the length ignore it: dry and wet would not line up.
inline size_t applyOpMix (Audio& a, int op, size_t s, size_t e, const float* p, float mix)
{
    if (mix >= 0.999f || kOps[op].changesLength) return applyOp (a, op, s, e, p);
    e = std::min (e, a.frames()); if (s >= e) return e; mix = std::max (0.f, mix);
    const Audio dry = a.slice (s, e); const size_t ne = applyOp (a, op, s, e, p);
    for (int c = 0; c < 2; ++c) for (size_t i = s; i < e && i < a.frames(); ++i) a.ch[c][i] = dry.ch[c][i - s] * (1.f - mix) + a.ch[c][i] * mix;
    return ne;
}

// ---------- spectral editing: STFT, Hann window, 75 percent overlap (same maths as docs/mockups/engine.js) ----------
constexpr int kSN = 2048, kSH = 512;
struct SRegion { double t0, t1, f0, f1; };          // a box on the picture: frames (time) and Hz (height)
struct SpectralClip { int nf = 0, nb = 0, kLo = 0; double sr = 48000.0, fc = 1000.0; std::vector<std::complex<float>> ch[2]; };

namespace detail
{
inline const std::vector<double>& swin()
{
    static const std::vector<double> w = [] { std::vector<double> v ((size_t) kSN); for (int i = 0; i < kSN; ++i) v[(size_t) i] = 0.5 - 0.5 * std::cos (2 * 3.14159265358979323846 * i / kSN); return v; }();
    return w;
}
inline void ifft (std::vector<std::complex<double>>& x) { for (auto& v : x) v = std::conj (v); fft (x); const double n = (double) x.size(); for (auto& v : x) v = std::conj (v) / n; }
// How much of every bin a set of boxes covers (0..1). The edge is soft: half a window in time, two bins in frequency.
inline bool maskBins (const std::vector<SRegion>& regions, double c, double sr, std::vector<double>& m)
{
    std::fill (m.begin(), m.end(), 0.0); bool any = false; const double fe = kSN / 2;
    for (const auto& r : regions)
    {
        const double tw = clampf ((float) ((c - r.t0) / fe + 0.5), 0.f, 1.f) * clampf ((float) ((r.t1 - c) / fe + 0.5), 0.f, 1.f); if (tw <= 0) continue;
        const double kLo = r.f0 * kSN / sr, kHi = r.f1 * kSN / sr; const int a = std::max (0, (int) std::floor (kLo) - 2), b = std::min (kSN / 2, (int) std::ceil (kHi) + 2);
        for (int k = a; k <= b; ++k) { const double fw = clampf ((float) ((k - kLo) / 2 + 0.5), 0.f, 1.f) * clampf ((float) ((kHi - k) / 2 + 0.5), 0.f, 1.f), v = tw * fw; if (v > m[(size_t) k]) { m[(size_t) k] = v; any = true; } }
    }
    return any;
}
// Runs `edit (spectrum, centreFrame, channel, frameIndex)` on every window that touches [s, e) and overlap-adds the result back.
template <class Edit>
inline void stft (Audio& a, long s, long e, Edit edit)
{
    const long L = e - s, n = (long) a.frames(); std::vector<double> outs[2] = { std::vector<double> ((size_t) L, 0.0), std::vector<double> ((size_t) L, 0.0) };
    std::vector<std::complex<double>> buf ((size_t) kSN); const auto& w = swin();
    const long j0 = (long) std::floor ((double) (s - kSN) / kSH) + 1, j1 = (long) std::floor ((double) (e - 1) / kSH);
    for (long j = j0; j <= j1; ++j)
    {
        const long st = j * kSH, c = st + kSN / 2;
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < kSN; ++i) { const long p = st + i; buf[(size_t) i] = { (p >= 0 && p < n ? (double) a.ch[ch][(size_t) p] : 0.0) * w[(size_t) i], 0.0 }; }
            fft (buf); edit (buf, (double) c, ch, j); ifft (buf);
            for (int i = 0; i < kSN; ++i) { const long p = st + i - s; if (p >= 0 && p < L) outs[ch][(size_t) p] += buf[(size_t) i].real() * w[(size_t) i]; }
        }
    }
    for (long i = 0; i < L; ++i) { a.ch[0][(size_t) (s + i)] = (float) (outs[0][(size_t) i] / 1.5); a.ch[1][(size_t) (s + i)] = (float) (outs[1][(size_t) i] / 1.5); }
}
inline bool regionSpan (const std::vector<SRegion>& regions, const Audio& a, long& s, long& e)
{
    double t0 = 1e18, t1 = -1e18; for (const auto& r : regions) { t0 = std::min (t0, r.t0); t1 = std::max (t1, r.t1); }
    s = std::max (0L, (long) std::floor (t0) - 2L * kSN); e = std::min ((long) a.frames(), (long) std::ceil (t1) + 2L * kSN); return e > s;
}
} // namespace detail

// cut: removes what is inside the boxes (the length stays). Otherwise the content of the boxes changes its level by gainDb.
inline void spectralEdit (Audio& a, const std::vector<SRegion>& regions, bool cut, double gainDb)
{
    long s, e; if (regions.empty() || a.frames() == 0 || ! detail::regionSpan (regions, a, s, e)) return;
    const double g = std::pow (10.0, gainDb / 20.0); std::vector<double> m ((size_t) kSN / 2 + 1); bool any = false;
    detail::stft (a, s, e, [&] (std::vector<std::complex<double>>& x, double c, int ch, long)
    {
        if (ch == 0) any = detail::maskBins (regions, c, a.sr, m);
        if (! any) return;
        for (int k = 0; k <= kSN / 2; ++k)
        {
            const double v = m[(size_t) k]; if (v <= 0) continue; const double gk = cut ? 1 - v : 1 + v * (g - 1);
            x[(size_t) k] *= gk; if (k > 0 && k < kSN / 2) x[(size_t) (kSN - k)] *= gk;
        }
    });
}

// Takes the piece of the picture inside the box (complex spectrum, both channels) so it can be pasted somewhere else.
// Spectral pencil: adds a sine that glides from hz0 to hz1 over frames f0..f1 (both channels). fi/fo are fade in and out lengths in frames.
// Returns the phase so the next piece continues without a click. Port of pencilTone() in the mockup.
inline double pencilTone (Audio& a, double f0, double f1, double hz0, double hz1, double amp, double ph, long fi, long fo)
{
    const long s = std::max (0l, (long) std::floor (f0)), e = std::min ((long) a.frames(), (long) std::ceil (f1)), n = e - s; if (n <= 0) return ph;
    const double w = 2 * 3.14159265358979323846 / a.sr;
    for (long i = 0; i < n; ++i)
    {
        ph += w * (hz0 + (hz1 - hz0) * ((double) i / (double) n)); double g = amp;
        if (fi && i < fi) g *= (double) i / (double) fi; if (fo && i >= n - fo) g *= (double) (n - i) / (double) fo;
        const float v = (float) (std::sin (ph) * g);
        for (int c = 0; c < 2; ++c) a.ch[c][(size_t) (s + i)] = std::max (-1.f, std::min (1.f, a.ch[c][(size_t) (s + i)] + v));
    }
    return std::fmod (ph, 2 * 3.14159265358979323846);
}

inline bool spectralCopy (const Audio& a, const SRegion& r, SpectralClip& clip)
{
    if (a.frames() == 0) return false;
    const double sr = a.sr; const int kLo = std::max (0, (int) std::floor (r.f0 * kSN / sr) - 2), kHi = std::min (kSN / 2, (int) std::ceil (r.f1 * kSN / sr) + 2), nb = kHi - kLo + 1;
    const long j0 = (long) std::ceil ((r.t0 - kSN / 4 - kSN / 2) / kSH), j1 = (long) std::floor ((r.t1 + kSN / 4 - kSN / 2) / kSH); const int nf = (int) std::max (1L, j1 - j0 + 1);
    clip = SpectralClip(); clip.nf = nf; clip.nb = nb; clip.kLo = kLo; clip.sr = sr; clip.fc = std::sqrt (std::max (20.0, r.f0) * r.f1);
    for (auto& c : clip.ch) c.assign ((size_t) nf * (size_t) nb, { 0.f, 0.f });
    std::vector<double> m ((size_t) kSN / 2 + 1); std::vector<std::complex<double>> buf ((size_t) kSN); const auto& w = detail::swin(); const long n = (long) a.frames();
    for (int f = 0; f < nf; ++f)
    {
        const long st = (j0 + f) * kSH, c = st + kSN / 2; detail::maskBins ({ r }, (double) c, sr, m);
        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < kSN; ++i) { const long p = st + i; buf[(size_t) i] = { (p >= 0 && p < n ? (double) a.ch[ch][(size_t) p] : 0.0) * w[(size_t) i], 0.0 }; }
            fft (buf);
            for (int b = 0; b < nb; ++b) { const int k = kLo + b; const auto v = buf[(size_t) k] * m[(size_t) k]; clip.ch[ch][(size_t) f * (size_t) nb + (size_t) b] = { (float) v.real(), (float) v.imag() }; }
        }
    }
    return true;
}

// Adds a copied piece back, its first frame at atFrame, its middle frequency at destHz (it can move up or down in pitch).
inline bool spectralPaste (Audio& a, const SpectralClip& clip, double atFrame, double destHz)
{
    if (clip.nf <= 0 || a.frames() == 0) return false;
    const double sr = a.sr; const long jt = (long) std::floor ((atFrame - kSN / 2) / kSH + 0.5); const long dk = (long) std::floor ((destHz - clip.fc) * kSN / sr + 0.5);
    const long s = std::max (0L, jt * kSH - 2L * kSN), e = std::min ((long) a.frames(), (jt + clip.nf) * kSH + 3L * kSN); if (e <= s) return false;
    detail::stft (a, s, e, [&] (std::vector<std::complex<double>>& x, double, int ch, long j)
    {
        const long f = j - jt; if (f < 0 || f >= clip.nf) return;
        const double th = 2 * 3.14159265358979323846 * (double) dk * kSH * (double) f / kSN; const std::complex<double> rot (std::cos (th), std::sin (th));
        for (int b = 0; b < clip.nb; ++b)
        {
            const long kk = clip.kLo + b + dk; if (kk < 1 || kk >= kSN / 2) continue;
            const auto u = clip.ch[ch][(size_t) f * (size_t) clip.nb + (size_t) b]; const std::complex<double> v = std::complex<double> (u.real(), u.imag()) * rot;
            x[(size_t) kk] += v; x[(size_t) (kSN - kk)] += std::conj (v);
        }
    });
    return true;
}

// ---------- the editor: selection, undo, clipboard, repeat last operation ----------
class Editor
{
public:
    Audio audio; size_t selA = 0, selB = 0; // no selection when selA == selB: operations then use the whole sound
    size_t cursor = 0;                      // where Paste goes when nothing is selected; set by clicks, Cut and Delete

    struct LastOp { int op = -1; float p[kMaxOpParams] = { 0 }; bool everything = false; float mix = 1.f; } last;

    void load (const Audio& a) { audio = a; selA = selB = 0; cursor = 0; undoStack.clear(); redoStack.clear(); histLabels.clear(); histPos = 0; last = LastOp(); }
    bool hasSelection() const { return selB > selA; }
    void setSelection (size_t a, size_t b) { if (a > b) std::swap (a, b); selA = std::min (a, audio.frames()); selB = std::min (b, audio.frames()); cursor = selA; }
    void setCursor (size_t c) { cursor = std::min (c, audio.frames()); selA = selB = 0; }
    size_t rangeStart() const { return hasSelection() ? selA : 0; }
    size_t rangeEnd() const { return hasSelection() ? selB : audio.frames(); }

    // everything: ignore the selection. mix: how much of the processed sound is blended in (0..1, not used by operations that change the length).
    bool apply (int op, const float* p, bool everything = false, float mix = 1.f)
    {
        if (op < 0 || op >= opCount || audio.frames() == 0) return false;
        const bool sel = hasSelection() && ! everything;
        pushUndo (kOps[op].name); const size_t s = sel ? selA : 0, e = sel ? selB : audio.frames(); const size_t ne = applyOpMix (audio, op, s, e, p, mix);
        if (sel) selB = ne; else if (kOps[op].changesLength) { selA = selB = 0; }
        last.op = op; for (int i = 0; i < kMaxOpParams; ++i) last.p[i] = p[i]; last.everything = everything; last.mix = mix; return true;
    }
    bool repeatLast() { return last.op >= 0 && apply (last.op, last.p, last.everything, last.mix); }

    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    void undo() { if (undoStack.empty()) return; redoStack.push_back (snap()); restore (undoStack.back()); undoStack.pop_back(); if (histPos > 0) --histPos; }
    void redo() { if (redoStack.empty()) return; undoStack.push_back (snap()); restore (redoStack.back()); redoStack.pop_back(); if (histPos < histLabels.size()) ++histPos; }
    // The history: one entry per change since the sound was loaded. Step 0 is the sound as loaded, step k the result of the k-th change.
    size_t historySteps() const { return histLabels.size() + 1; }
    size_t historyPos() const { return histPos; }
    const char* historyLabel (size_t step) const { return step == 0 || step > histLabels.size() ? "Start" : histLabels[step - 1].c_str(); }
    void jumpToStep (size_t step) { step = std::min (step, histLabels.size()); while (histPos > step && canUndo()) undo(); while (histPos < step && canRedo()) redo(); }

    void copy() { if (hasSelection()) clip = audio.slice (selA, selB); }
    void cut() { if (!hasSelection()) return; clip = audio.slice (selA, selB); pushUndo ("Cut"); audio.erase (selA, selB); cursor = selA; selB = selA; }
    void deleteSelection() { if (!hasSelection()) return; pushUndo ("Delete"); audio.erase (selA, selB); cursor = selA; selB = selA; }
    void cropToSelection() { if (!hasSelection()) return; pushUndo ("Crop"); audio = audio.slice (selA, selB); selA = 0; selB = audio.frames(); }
    void paste() { if (clip.frames() == 0) return; pushUndo ("Paste"); const size_t at = hasSelection() ? selA : std::min (cursor, audio.frames()); insert (at, clip); selA = at; selB = at + clip.frames(); }
    void insertSilenceAtSelection (size_t n) { pushUndo ("Insert silence"); const size_t at = rangeStart(); audio.insertSilence (at, n); selA = at; selB = at + n; }
    // Puts a recording into the sound. mode: 0 replace everything, 1 append at the end, 2 replace the selection (punch), 3 insert at the start of the selection.
    void takeRecording (const Audio& rec, int mode)
    {
        if (rec.frames() == 0) return;
        if (mode == 0 || audio.frames() == 0) { load (rec); return; }
        pushUndo (mode == 1 ? "Record (append)" : mode == 2 ? "Record (punch in)" : "Record (insert)");
        if (mode == 1) { const size_t at = audio.frames(); insert (at, rec); selA = at; selB = at + rec.frames(); }
        else if (mode == 2 && hasSelection()) { const size_t a = selA; audio.erase (selA, selB); insert (a, rec); selA = a; selB = a + rec.frames(); }
        else { const size_t at = rangeStart(); insert (at, rec); selA = at; selB = at + rec.frames(); }
    }
    // Moves a position to the nearest point where the wave crosses zero, within radius frames.
    size_t snapToZero (size_t pos, size_t radius) const
    {
        const size_t n = audio.frames(); if (n < 2) return pos; pos = std::min (pos, n - 1); auto m = [&] (size_t i) { return 0.5f * (audio.ch[0][i] + audio.ch[1][i]); };
        for (size_t d = 0; d <= radius; ++d)
        {
            if (pos >= d && pos - d + 1 < n && m (pos - d) * m (pos - d + 1) <= 0.f) return pos - d;
            if (pos + d + 1 < n && m (pos + d) * m (pos + d + 1) <= 0.f) return pos + d;
        }
        return pos;
    }
    // Spectral editing: boxes of time and frequency on the spectral view. One undo step each.
    bool spectralEdit (bool cut, const std::vector<SRegion>& regions, double gainDb)
    {
        if (audio.frames() == 0 || regions.empty()) return false;
        pushUndo (cut ? "Spectral cut" : "Spectral amp"); mc::spectralEdit (audio, regions, cut, gainDb); return true;
    }
    bool spectralCopy (const SRegion& r) { return mc::spectralCopy (audio, r, sclip); }
    bool spectralPaste (double atFrame, double destHz) { if (sclip.nf <= 0 || audio.frames() == 0) return false; pushUndo ("Spectral paste"); return mc::spectralPaste (audio, sclip, atFrame, destHz); }
    // Runs a change of the sound as one undo step, for the DSP that lives in MeowDsp.h (warp, pitch shift). fn (Audio&) may also move selA and selB.
    // Spectral eraser and pencil: also one history step per stroke. dropStroke() takes the step back out when the stroke changed nothing.
    bool beginStroke (const char* label) { if (audio.frames() == 0) return false; pushUndo (label); return true; }
    void dropStroke() { if (undoStack.empty()) return; undoStack.pop_back(); if (! histLabels.empty()) histLabels.pop_back(); histPos = histLabels.size(); }
    void eraseBoxes (const std::vector<SRegion>& r) { if (audio.frames() > 0 && ! r.empty()) mc::spectralEdit (audio, r, true, 0.0); }
    double tonePiece (double f0, double f1, double hz0, double hz1, double amp, double ph, long fi, long fo) { return mc::pencilTone (audio, f0, f1, hz0, hz1, amp, ph, fi, fo); }
    // Waveform pencil: one stroke is one history step. beginPen() once, then pen() for every mouse move, with the last point and the new one.
    // Samples between the two points are set on a straight line (so a fast drag leaves no gaps), values stay inside -1..1.
    bool beginPen() { if (audio.frames() == 0) return false; pushUndo ("Pencil"); return true; }
    void pen (int ch, double f0, float v0, double f1, float v1)
    {
        const size_t n = audio.frames(); if (n == 0 || ch < 0 || ch > 1) return;
        if (f1 < f0) { std::swap (f0, f1); std::swap (v0, v1); }
        const long a = std::max (0l, (long) std::floor (f0 + 0.5)), b = std::min ((long) n - 1, (long) std::floor (f1 + 0.5));
        for (long i = a; i <= b; ++i)
        {
            const double t = f1 > f0 ? ((double) i - f0) / (f1 - f0) : 0.0;
            audio.ch[ch][(size_t) i] = std::max (-1.f, std::min (1.f, (float) (v0 + (v1 - v0) * std::min (1.0, std::max (0.0, t)))));
        }
    }
    template <class Fn> bool transform (const char* label, Fn fn) { if (audio.frames() == 0) return false; pushUndo (label); fn (audio); return true; }
    bool hasSpectralClip() const { return sclip.nf > 0; }
    double spectralClipHz() const { return sclip.fc; }
    const Audio& clipboard() const { return clip; }
    void setUndoLimitBytes (size_t b) { limitBytes = b; }

private:
    struct Snap { Audio a; size_t sa, sb; };
    std::vector<Snap> undoStack, redoStack; std::vector<std::string> histLabels; size_t histPos = 0; Audio clip; SpectralClip sclip; size_t limitBytes = 400u * 1024u * 1024u;
    Snap snap() const { return { audio, selA, selB }; }
    void restore (const Snap& s) { audio = s.a; selA = s.sa; selB = s.sb; }
    void insert (size_t at, const Audio& x) { for (int c = 0; c < 2; ++c) audio.ch[c].insert (audio.ch[c].begin() + (std::ptrdiff_t) std::min (at, audio.frames()), x.ch[c].begin(), x.ch[c].end()); }
    void pushUndo (const char* label)
    {
        undoStack.push_back (snap()); redoStack.clear(); histLabels.resize (histPos); histLabels.push_back (label); histPos = histLabels.size();
        size_t bytes = 0; for (auto& s : undoStack) bytes += s.a.frames() * 8;
        while (undoStack.size() > 1 && bytes > limitBytes) { bytes -= undoStack.front().a.frames() * 8; undoStack.erase (undoStack.begin()); if (! histLabels.empty()) histLabels.erase (histLabels.begin()); if (histPos > 0) --histPos; }
    }
};

// ---------- the recorder: always listening, so it can include what happened just before you pressed record ----------
class Recorder
{
public:
    enum Mode { Off, Immediate, Threshold };
    void prepare (double sampleRate, double captureSeconds = 30.0)
    {
        sr = sampleRate; cap = (size_t) (captureSeconds * sampleRate) + 1; ring[0].assign (cap, 0.f); ring[1].assign (cap, 0.f); w = 0; filled = 0; recording = false; mode = Off; rec = Audio(); rec.sr = sr;
    }
    // Immediate: starts at once. Threshold: waits until the signal passes thresholdDb. preRollMs of earlier sound is included.
    void arm (Mode m, float thresholdDb = -40.f, double preRollMs = 0.0)
    {
        mode = m; thr = dbToLin (thresholdDb); preRoll = (size_t) std::llround (std::max (0.0, preRollMs) * 0.001 * sr); rec = Audio(); rec.sr = sr; recording = false;
        if (m == Immediate) begin();
    }
    bool isRecording() const { return recording; }
    bool isArmed() const { return mode != Off && !recording; }
    size_t recordedFrames() const { return rec.frames(); }
    void process (const float* l, const float* r, size_t n)
    {
        for (size_t i = 0; i < n; ++i)
        {
            const float x = l[i], y = r ? r[i] : l[i];
            if (mode == Threshold && !recording && std::max (std::fabs (x), std::fabs (y)) >= thr) begin();
            if (recording && rec.frames() < maxFrames) { rec.ch[0].push_back (x); rec.ch[1].push_back (y); }
            ring[0][w] = x; ring[1][w] = y; if (++w >= cap) w = 0; if (filled < cap) ++filled;
        }
    }
    Audio stop() { recording = false; mode = Off; Audio o = std::move (rec); rec = Audio(); rec.sr = sr; return o; }
    // The last `seconds` of sound, even if nothing was recording.
    Audio captureLast (double seconds) const
    {
        Audio o; o.sr = sr; size_t want = std::min (filled, (size_t) std::llround (seconds * sr)); o.resize (want);
        for (size_t i = 0; i < want; ++i) { const size_t k = (w + cap - want + i) % cap; o.ch[0][i] = ring[0][k]; o.ch[1][i] = ring[1][k]; }
        return o;
    }
    size_t maxFrames = (size_t) 48000 * 60 * 20; // 20 minutes at 48 kHz, then it stops adding
private:
    double sr = 48000; size_t cap = 1, w = 0, filled = 0, preRoll = 0; std::vector<float> ring[2]; Audio rec; bool recording = false; Mode mode = Off; float thr = 0.01f;
    void begin() { recording = true; const Audio pre = captureLast ((double) std::min (preRoll, filled) / sr); rec.ch[0] = pre.ch[0]; rec.ch[1] = pre.ch[1]; }
};
} // namespace mc
