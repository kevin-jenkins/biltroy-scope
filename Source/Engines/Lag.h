/*
  ==============================================================================
    Lag.h  —  the delay of Post behind Pre: one estimate from a stretch of
    audio, and the lag held from those estimates over time. Free of JUCE so
    the unit tests can check them directly.
  ==============================================================================
*/

#pragma once

#include "Dsp/Fft.h"
#include "StepMark.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace scope::analysis
{
    //==========================================================================
    // Latency of Post behind Pre — everything between the Pre and Post
    // instances, which a host keeps even when they are bypassed.
    //
    // pre and post hold the same stretch of time (n samples each, newest last).
    // Coarse pass: envelopes in 1 ms bins, Post's last 1.5 s slid against Pre
    // over 0..250 ms, best Pearson match accepted if r > 0.7 and it is a sharp
    // peak. Envelopes, so it works on any programme material and survives EQ /
    // saturation changing the waveform. A low-frequency phase shift can move
    // the envelope a bin. The envelope is the signal's energy smoothed over
    // kEnvelopeMs (twice, a triangle), not each bin's peak: a held note's
    // peaks, sampled in 1 ms bins, beat against the bins into a ripple that
    // matches at many lags, and a bass's half-cycles do the same; smoothed,
    // the note is the slow decay it sounds like. A slow decay matches
    // almost as well kCoarseApartMs either side, so the sharp-peak test then
    // gives no answer for a window holding only the note, where the mix's
    // hits still peak sharply. The peak envelopes still propose a bin too
    // (they follow onsets, which the smoothed energy's centre doesn't), and
    // the fine pass's two answers are settled by the waveform; where the
    // smoothed envelopes match nothing (a fast limiter), the peaks alone answer.
    // Fine pass: cross-correlation of Post's last kFineMs with Pre, within
    // kFineSpanBins envelope bins of the coarse answer, by magnitude so a
    // polarity-inverting plugin still lines up. PHAT-weighted (each bin's
    // cross-spectrum scaled to unit magnitude, as the EQ curve's latency):
    // every frequency gets the same vote, so a mix's loud lows, which a low
    // cut or a low bell shifts by milliseconds, and a sustained note's few
    // harmonics, which repeat every period, can't outvote the rest. A peak on
    // an edge of the search range (other than lag 0) means the true peak lies
    // outside it: no answer; so does a weak one. Then a plain correlation
    // decides (Post's own noise can drown the few bins a bass-only mix
    // fills), and if that peak is on an edge too, there is no fine answer.
    // Near-equal peaks, a sustained note's periods, go to the one nearest the
    // coarse answer. A minimum-phase filter's group delay where most of the
    // spectrum is (a high cut) still moves the estimate, and so does a low cut
    // on a mix with nothing above the band it shifts: there the filter delays
    // all there is. A window holding only a pure tone can land half a period
    // off when its inverted peak is the higher one: a tone alone doesn't say
    // which way round the plugin is.
    // Where neither envelope matches anything, the waveform alone is searched
    // over the whole range: steady noise (the EQ curve's) has no envelope to
    // match, and a distortion flattens it further, but by Bussgang's theorem
    // its waveform still follows Pre's closely. A tone's periods tie in the
    // plain correlation there, and so do a dry signal and an echo as loud:
    // neither gives an answer.
    //
    // Returns the lag in samples, or -1 when the audio gives no confident
    // answer (too short, too steady, silent, or no convincing match).
    //==========================================================================
    static constexpr int kLagWindowMs = 1500, kMaxLagMs = 250;
    static constexpr int kLagEstimateIntervalMs = 500;   // how often LagTracker re-estimates

    namespace lag
    {
        static constexpr int    kFineMs           = 500;    // fine-pass length: long, to average the mix
        static constexpr int    kFineSpanBins     = 2;      // ± envelope bins around the coarse answer
        static constexpr double kPhatMinPeakShare = 0.15;   // of the PHAT correlation's energy over the range
        static constexpr double kPlainMinMatch    = 0.5;    // plain peak / the segments' energies (1: a pure delay)
        static constexpr double kNearTie          = 0.9;    // a local peak this close to the highest one ties with it
        // The waveform search's plain peak over the correlation's RMS across
        // 0..kMaxLagMs. Unrelated noise peaks about 5 times over (the
        // highest of thousands of lags); a band-limited distortion's
        // match, about 30 times, at any rate.
        static constexpr double kWaveMinPeakToRms = 10.0;
        static constexpr int    kEnvelopeMs       = 10;     // energy smoothing, applied twice
        // The coarse match must be a sharp peak: its envelope correlation at
        // least kCoarseMargin over the match kCoarseApartMs to either side.
        // Not wider than the smoothing (2 * kEnvelopeMs across), or every
        // peak is broad there. Measured over held notes from 196 Hz to 1.76 kHz,
        // with and without an EQ and tremolo, and over the mix, pads,
        // compressors and a sub: 0.05 at 10 ms is clear of both ends (a 6.7 Hz
        // tremolo slips at 0.03; 0.1 refuses most windows the mix passes through).
        static constexpr int    kCoarseApartMs    = 10;
        static constexpr float  kCoarseMargin     = 0.05f;
        static constexpr float  kPeakMinSd        = 1.0e-4f;
        static constexpr float  kSmoothedMinSd    = 1.0e-5f;

        inline int envelopeSamples (double sampleRate)
        {
            return std::max (1, (int) std::lround (kEnvelopeMs * 1.0e-3 * sampleRate));
        }

        // `bins` envelope values of B samples each, for x[0 .. bins * B): the
        // RMS over a trailing triangle 2W wide (a W-sample box of x², twice),
        // read at each bin's last sample. Reads 2W samples before x. Trailing,
        // so Pre and Post, filtered alike, keep their lag.
        inline void envelope (const float* x, int bins, int B, int W, std::vector<float>& out)
        {
            const int len = bins * B, off = 2 * W;
            std::vector<double> box ((size_t) (len + off));   // the first box, from x[-off]
            double acc = 0.0;
            for (int i = 0; i < len + off; ++i)
            {
                const double v = x[i - off];
                acc += v * v;
                if (i >= W) { const double o = x[i - off - W]; acc -= o * o; }
                box[(size_t) i] = acc / W;
            }
            out.assign ((size_t) bins, 0.0f);
            acc = 0.0;
            for (int i = 0; i < len + off; ++i)
            {
                acc += box[(size_t) i];
                if (i >= W) acc -= box[(size_t) (i - W)];
                const int k = i - off + 1;   // samples of x[0 ..) through i
                if (k > 0 && k % B == 0)
                    out[(size_t) (k / B - 1)] = (float) std::sqrt (std::max (0.0, acc / W));
            }
        }

        // Each bin's peak, the earlier envelope: it keeps the onsets a
        // fast limiter lets through, which the smoothed energy loses.
        inline void peakEnvelope (const float* x, int bins, int B, std::vector<float>& out)
        {
            out.assign ((size_t) bins, 0.0f);
            for (int b = 0; b < bins; ++b)
            {
                float pk = 0.0f;
                for (int i = 0; i < B; ++i) pk = std::max (pk, std::abs (x[b * B + i]));
                out[(size_t) b] = pk;
            }
        }

        enum class Coarse { Found, NoMatch, Ambiguous };

        // Slides Post's last kLagWindowMs envelope bins against Pre's over
        // 0..kMaxLagMs. Found: the best Pearson match is over 0.7 and a sharp
        // peak (kCoarseMargin over the match kCoarseApartMs either side).
        // A repeat elsewhere in the range that matches nearly as well (a
        // gated pad, a click, a held note's tremolo) is not refused: the best
        // is right for steady rhythms, though a tremolo of 10 Hz or more on
        // a held note can pick a repeat, as the peak envelopes did.
        // `W` > 0: the smoothed envelope of that many samples; 0: the peaks.
        // `sharp` false skips the sharp-peak test: a saturated hit's peaks are
        // flat-topped, and the smoothed pass has already refused held notes.
        inline Coarse coarseMatch (const float* pre, const float* post, int n, int B, int W, int& bins, bool sharp = true)
        {
            constexpr int N = kLagWindowMs, L = kMaxLagMs;
            std::vector<float> ePre, ePost;
            if (W > 0)
            {
                envelope (pre  + (n - (N + L) * B), N + L, B, W, ePre);
                envelope (post + (n -  N      * B), N,     B, W, ePost);
            }
            else
            {
                peakEnvelope (pre  + (n - (N + L) * B), N + L, B, ePre);
                peakEnvelope (post + (n -  N      * B), N,     B, ePost);
            }
            // Too steady or quiet to locate anything. Smoothing leaves the
            // energy's spread several times smaller than the peaks'.
            const float minSd = W > 0 ? kSmoothedMinSd : kPeakMinSd;

            auto meanSd = [] (const float* x, int m, float& mean, float& sd)
            {
                double s = 0.0, s2 = 0.0;
                for (int i = 0; i < m; ++i) { s += x[i]; s2 += (double) x[i] * x[i]; }
                mean = (float) (s / m);
                sd   = (float) std::sqrt (std::max (0.0, s2 / m - (s / m) * (s / m)));
            };
            float pm, ps;
            meanSd (ePost.data(), N, pm, ps);
            if (ps < minSd) return Coarse::NoMatch;

            std::vector<float> rAt ((size_t) L + 1, -1.0f);
            float bestR = 0.0f; int best = -1;
            for (int lag = 0; lag <= L; ++lag)
            {
                const float* x = ePre.data() + (L - lag);   // Pre, `lag` ms earlier than Post
                float xm, xs;
                meanSd (x, N, xm, xs);
                if (xs < minSd) continue;
                double c = 0.0;
                for (int i = 0; i < N; ++i) c += (double) (x[i] - xm) * (ePost[(size_t) i] - pm);
                const float r = (float) (c / N) / (xs * ps);
                rAt[(size_t) lag] = r;
                if (r > bestR) { bestR = r; best = lag; }
            }
            if (best < 0 || bestR <= 0.7f) return Coarse::NoMatch;

            float beside = -1.0f;   // the match kCoarseApartMs to either side
            if (best - kCoarseApartMs >= 0) beside = std::max (beside, rAt[(size_t) (best - kCoarseApartMs)]);
            if (best + kCoarseApartMs <= L) beside = std::max (beside, rAt[(size_t) (best + kCoarseApartMs)]);
            if (sharp && bestR - beside < kCoarseMargin) return Coarse::Ambiguous;   // a broad match: a held note alone
            bins = best;
            return Coarse::Found;
        }

        // What a correlation peak must show to be an answer.
        struct PeakTest
        {
            double minPeakShare = 0.0;   // its share of the correlation's energy over the search range
            double minMatch     = 0.0;   // it normalised by the two segments' energies
            double minPeakToRms = 0.0;   // it over the correlation's RMS across the search range
            bool   unique       = false; // no other local peak may nearly tie with it: no coarse answer to settle a tie
        };

        // Spectra of the fine pass's two segments, zero-padded to N so the
        // correlation doesn't wrap: Post's last W samples, and Pre from lag hi
        // back to lag lo before them.
        struct FineSpectra
        {
            int lo = 0, hi = 0, coarse = 0;   // the search range and the coarse answer it's centred on
            std::vector<double> preRe, preIm, postRe, postIm;
        };

        inline FineSpectra fineSpectra (const float* pre, const float* post, int n, int W, int lo, int hi, int coarse)
        {
            const int span = hi - lo;
            int N = 1;
            while (N < W + span) N <<= 1;
            FineSpectra s;
            s.lo = lo;
            s.hi = hi;
            s.coarse = coarse;
            for (auto* v : { &s.preRe, &s.preIm, &s.postRe, &s.postIm }) v->assign ((size_t) N, 0.0);
            for (int i = 0; i < W + span; ++i) s.preRe [(size_t) i] = pre [n - W - hi + i];
            for (int i = 0; i < W; ++i)        s.postRe[(size_t) i] = post[n - W + i];
            fftInPlace (s.preRe, s.preIm);
            fftInPlace (s.postRe, s.postIm);
            return s;
        }

        enum class Weighting { Phat, Plain };

        // Whether |c[0 ..= span]| has a local peak within kNearTie of `peak`
        // more than a sample from its top at index `top` (the top's
        // neighbours are its own shoulders). The ends count against their one neighbour: a dry signal at
        // lag 0 ties with an echo as surely as one inside the range does.
        inline bool nearTieElsewhere (const std::vector<double>& c, int span, int top, double peak)
        {
            for (int k = 0; k <= span; ++k)
            {
                const double v = std::abs (c[(size_t) k]);
                const bool localPeak = (k == 0    || v >= std::abs (c[(size_t) k - 1]))
                                    && (k == span || v >= std::abs (c[(size_t) k + 1]));
                if (localPeak && v >= kNearTie * peak && std::abs (k - top) > 1) return true;
            }
            return false;
        }

        // The lag in [lo, hi] with the largest |correlation|, through
        // c[k] = sum_i pre[n - W - hi + i + k] · post[n - W + i], the
        // correlation at lag hi - k. Local peaks of the same sign that nearly
        // tie with it (a note's periods) go to the one nearest the coarse
        // answer, which saw the note's onset. Opposite signs don't tie: on a
        // sine, half a period off matches as well, inverted. -1 if the segments share nothing
        // (silence), the peak sits on an edge of the range other than lag 0,
        // or it fails `test` (with `unique`, any near tie fails it).
        inline int correlationPeak (const FineSpectra& s, Weighting weighting, PeakTest test)
        {
            const size_t N = s.preRe.size();
            std::vector<double> xr (N, 0.0), xi (N, 0.0);
            double ePre = 0.0, ePost = 0.0;   // N times each segment's energy (Parseval)
            for (size_t k = 0; k < N; ++k)
            {
                ePre  += s.preRe [k] * s.preRe [k] + s.preIm [k] * s.preIm [k];
                ePost += s.postRe[k] * s.postRe[k] + s.postIm[k] * s.postIm[k];
                // conj(P)·Q, whose forward FFT is N·c (c is real).
                double re = s.preRe[k] * s.postRe[k] + s.preIm[k] * s.postIm[k];
                double im = s.preRe[k] * s.postIm[k] - s.preIm[k] * s.postRe[k];
                if (weighting == Weighting::Phat)
                {
                    const double mag = std::sqrt (re * re + im * im);
                    if (! (mag > 1.0e-30)) continue;   // nothing shared here (or not a number)
                    re /= mag;
                    im /= mag;
                }
                xr[k] = re;
                xi[k] = im;
            }
            fftInPlace (xr, xi);

            double peak = 0.0, energy = 0.0, peakSigned = 0.0;
            int best = -1;
            for (int k = 0; k <= s.hi - s.lo; ++k)
            {
                const double c = std::abs (xr[(size_t) k]);
                energy += c * c;
                if (c > peak) { peak = c; peakSigned = xr[(size_t) k]; best = s.hi - k; }
            }
            if (test.unique && peak > 0.0 && nearTieElsewhere (xr, s.hi - s.lo, s.hi - best, peak)) return -1;
            for (int k = 1; k < s.hi - s.lo && peak > 0.0; ++k)
            {
                const double c = std::abs (xr[(size_t) k]);
                const bool localPeak = c >= std::abs (xr[(size_t) k - 1]) && c >= std::abs (xr[(size_t) k + 1]);
                const int  lag = s.hi - k;
                const bool samePolarity = (xr[(size_t) k] > 0.0) == (peakSigned > 0.0);   // not a sine's half period
                if (localPeak && samePolarity && c >= kNearTie * peak
                    && std::abs (lag - s.coarse) < std::abs (best - s.coarse))
                    best = lag;
            }
            const bool onEdge = best == s.hi || (best == s.lo && s.lo > 0);
            // For the plain weighting the peak is N·c, so peak / sqrt (ePre·ePost)
            // is the correlation normalised by the segments' energies.
            const double rms  = std::sqrt (energy / (s.hi - s.lo + 1));
            const bool weak   = peak * peak < test.minPeakShare * energy
                             || peak < test.minMatch * std::sqrt (ePre * ePost)
                             || peak < test.minPeakToRms * rms;
            return onEdge || weak ? -1 : best;
        }

        // The fine pass around a coarse answer of `coarse` samples (B a bin).
        // |Plain correlation| of Post's last kFineMs with Pre `lag` samples
        // earlier, normalised by both segments' energies: 1 for a pure delay.
        inline double waveformMatch (const float* pre, const float* post, int n, double sampleRate, int lag)
        {
            const int W = (int) std::lround (kFineMs * 1.0e-3 * sampleRate);
            if (lag < 0 || W + lag > n) return 0.0;
            const float* q = post + (n - W);
            const float* p = pre  + (n - W - lag);
            double c = 0.0, ep = 0.0, eq = 0.0;
            for (int i = 0; i < W; ++i)
            {
                c  += (double) p[i] * q[i];
                ep += (double) p[i] * p[i];
                eq += (double) q[i] * q[i];
            }
            return ep > 0.0 && eq > 0.0 ? std::abs (c) / std::sqrt (ep * eq) : 0.0;
        }

        inline int fineLag (const float* pre, const float* post, int n, double sampleRate, int coarse, int B)
        {
            const int W  = (int) std::lround (kFineMs * 1.0e-3 * sampleRate);
            const int lo = std::max (0, coarse - kFineSpanBins * B);
            const int hi = std::min (coarse + kFineSpanBins * B, n - W);
            const auto spectra = fineSpectra (pre, post, n, W, lo, hi, coarse);
            const int phat = correlationPeak (spectra, Weighting::Phat, { kPhatMinPeakShare, 0.0 });
            return phat >= 0 ? phat : correlationPeak (spectra, Weighting::Plain, { 0.0, kPlainMinMatch });
        }

        // No coarse answer: neither envelope matches anything (steady noise,
        // which a distortion flattens further), so the waveform is searched
        // over the whole range. The plain correlation must have one peak,
        // standing well clear of the rest of the range: unrelated noise's
        // highest lag doesn't, and a tone's periods, or a dry signal and an
        // echo as loud, tie (PHAT's equal vote can give a tone a single
        // peak). PHAT then places that peak, which a filter after the
        // distortion moves less. Where Post fills too little of the spectrum
        // for PHAT's peak to stand out (a cabinet's low-pass, a high sample
        // rate), the plain peak answers, a filter's group delay late. A
        // silent Post has nothing to search.
        inline int waveformLag (const float* pre, const float* post, int n, double sampleRate, int B)
        {
            const int W  = (int) std::lround (kFineMs * 1.0e-3 * sampleRate);
            if (std::all_of (post + (n - W), post + n, [] (float v) { return v == 0.0f; })) return -1;
            const int hi = std::min (kMaxLagMs * B, n - W);
            const auto spectra = fineSpectra (pre, post, n, W, 0, hi, 0);
            const int plain = correlationPeak (spectra, Weighting::Plain, { 0.0, 0.0, kWaveMinPeakToRms, true });
            if (plain < 0) return -1;
            const int phat = correlationPeak (spectra, Weighting::Phat, { kPhatMinPeakShare, 0.0 });
            return phat >= 0 ? phat : plain;
        }
    }

    inline int requiredLagSamples (double sampleRate)
    {
        const int B = std::max (1, (int) std::lround (sampleRate / 1000.0));
        // + the envelope's history before Pre's oldest bin.
        return (kLagWindowMs + kMaxLagMs + 1) * B + 2 * lag::envelopeSamples (sampleRate);
    }

    inline int estimateLag (const float* pre, const float* post, int n, double sampleRate)
    {
        if (sampleRate <= 0.0 || n < requiredLagSamples (sampleRate)) return -1;
        const int B = std::max (1, (int) std::lround (sampleRate / 1000.0));

        // Two coarse answers. The smoothed envelopes refuse a held note (a
        // broad match) and aren't fooled by its ripple, but their best bin
        // follows the energy's centre, which saturation, a doubler or a chorus
        // moves later than the fine pass can reach. The peak envelopes follow
        // onsets, which no plugin moves, but ripple on a held note. Unless
        // the smoothed pass refused, each proposes a coarse bin, the fine pass
        // runs from each, and the waveform decides: the answer that matches
        // Post's waveform better. Where the smoothed envelopes match nothing
        // at all (a fast limiter flattens the energy), the peaks alone answer,
        // under the sharp-peak test; where neither envelope matches, the
        // waveform alone.
        int smoothedBin = -1, peakBin = -1;
        const auto smoothed = lag::coarseMatch (pre, post, n, B, lag::envelopeSamples (sampleRate), smoothedBin);
        if (smoothed == lag::Coarse::Ambiguous) return -1;
        const bool fallback = smoothed == lag::Coarse::NoMatch;
        const auto peaks = lag::coarseMatch (pre, post, n, B, 0, peakBin, fallback);
        if (fallback)
        {
            if (peaks == lag::Coarse::Found) return lag::fineLag (pre, post, n, sampleRate, peakBin * B, B);
            return peaks == lag::Coarse::NoMatch ? lag::waveformLag (pre, post, n, sampleRate, B) : -1;
        }

        const int fromSmoothed = lag::fineLag (pre, post, n, sampleRate, smoothedBin * B, B);
        if (peaks != lag::Coarse::Found || peakBin == smoothedBin) return fromSmoothed;
        const int fromPeaks = lag::fineLag (pre, post, n, sampleRate, peakBin * B, B);
        if (fromSmoothed < 0 || fromPeaks < 0) return std::max (fromSmoothed, fromPeaks);
        return lag::waveformMatch (pre, post, n, sampleRate, fromPeaks)
                   > lag::waveformMatch (pre, post, n, sampleRate, fromSmoothed) ? fromPeaks : fromSmoothed;
    }

    //==========================================================================
    // The delay from the Attack/Release step: a tone at `toneHz` that
    // Pre steps in level. A tone is the same a period on, and the same
    // inverted half a period on, so estimateLag can land a half or a whole
    // period out on it (22 samples at 44.1 kHz through a compressor that
    // adds none). A rising edge of the step can't be, if it is matched over
    // the right stretch: the quiet tone just before the edge and the first
    // loud period after it. Normalised over that stretch, Post matches Pre
    // all but exactly at the plugin's delay, whatever the plugin's gain does
    // over the periods after (a compressor clamping down, a gate opening):
    // a period late, Post's quiet part holds a loud period Pre's doesn't; a
    // half period either way, the loud parts are different lengths; and a
    // window of steady tone matches at most sqrt (P / (quiet + P)), well
    // under kMinMatch. A plugin whose gain swings within that first period
    // (a gate opening) matches nowhere well enough, and gives no answer:
    // its delay can't be told from its opening. Nor can a low tone's, whose
    // period is long next to how fast a compressor's gain moves: a tone
    // under 500 Hz (kMaxPeriodMs) gives no answer either. With no answer,
    // the delay found before the step stands.
    //
    // A compressor with a fast attack, or a limiter with a short lookahead,
    // moves its gain within that first period too, though its delay is
    // there to read. So Pre marks the quiet tone before each rise
    // (StepMark.h), where a compressor's or a limiter's gain has settled,
    // and each edge is first timed from its mark: Pre's stretch from the
    // margin before the burst to the guard before the rise, matched as the
    // edge's, to kMinMatch. Only where Pre's stretch holds the mark (it
    // doesn't match itself a half or a whole period on, kMarkMaxSelfMatch:
    // a plain tone does): a step from elsewhere, or a level too short to
    // hold the mark, has none, and a mark the plugin's gain moves over
    // matches nowhere well enough. Either way the edge itself is timed
    // instead. Pre marks only rises found here as edges (kMinRiseDb), so a
    // second mark within the search is a second edge, which the spacing
    // check below refuses.
    //
    // An edge is the first sample at twice the peak of the kQuietMs before
    // it, with a period after it kMinStepDb over that peak: found locally,
    // so a step of three levels has two, and a middle level doesn't make
    // one. A quiet stretch of exact zeros is a gap in Pre's capture, not
    // the step, and makes none. A step whose cycle is within kMaxLagMs gives
    // no answer: its edges repeat within the search, so a delay a cycle out
    // matches as well as the true one. Post's window holds audio up to a
    // search older than Pre's, so an edge is timed only a search and a mark
    // in from Pre's window's start (and a search from its end), where any
    // rise within reach of it is in Pre's window to be seen. The answer is the median over the
    // first kMaxEdges edges, or -1 with none. `stop` ends the search early
    // (with -1). What's found is the delay at the step's tone: a plugin that
    // shifts the tone's phase reads its phase delay there too.
    namespace step
    {
        static constexpr double kMinStepDb = 12.0;   // a period after an edge, this far over the quiet before it
        static constexpr double kQuietMs   = 5.0;    // the quiet stretch before an edge, at least two periods
        static constexpr double kMinMatch  = 0.99;   // normalised match at the delay (1: a gain alone)
        static constexpr int    kMaxEdges  = 3;      // edges a window is searched for
        static constexpr double kMaxPeriodMs = 2.0;  // the longest period read (tones from 500 Hz)
        static constexpr double kMarkMaxSelfMatch = 0.9;   // Pre's marked stretch against itself, a half to 1.5 periods on
        // Every rise Pre marks is an edge here, with room for a rise read a
        // little short: the edges' spacing check then covers the marks.
        static_assert (stepmark::kMinRiseDb >= kMinStepDb + 3.0, "a marked rise must be an edge");

        // Rising edges in x: first samples at twice the peak of the `quiet`
        // samples ending half a period before them (a low tone takes that
        // long to rise), with a period after kMinStepDb over that peak.
        inline std::vector<int> risingEdges (const float* x, int n, int quiet, int period)
        {
            const float step = (float) std::pow (10.0, kMinStepDb / 20.0);
            const int half = period / 2;
            std::vector<int> edges;
            std::vector<int> q;   // the trailing window's falling maxima, oldest first from `head`
            size_t head = 0;
            int calm = 0;         // no edge before this: the last one's loud period
            for (int i = 0; i < n; ++i)
            {
                const int in = i - half;   // the newest sample in the trailing window
                if (in < 0) continue;
                while (q.size() > head && std::abs (x[q.back()]) <= std::abs (x[in])) q.pop_back();
                q.push_back (in);
                while (q[head] <= in - quiet) ++head;
                if (in + 1 < quiet || i < calm || i + period > n) continue;
                const float qpk = std::abs (x[q[head]]);
                if (! (qpk > 0.0f) || std::abs (x[i]) < 2.0f * qpk) continue;
                float pk = 0.0f;
                for (int j = i; j < i + period; ++j) pk = std::max (pk, std::abs (x[j]));
                if (pk < step * qpk) continue;
                edges.push_back (i);
                calm = i + period;
            }
            return edges;
        }

        // The delay 0..limit at which Post best matches Pre's w samples from
        // `a`, normalised; -1 if none reaches kMinMatch, or if stopped.
        inline int bestMatch (const float* pre, const float* post, int a, int w, int limit,
                              const std::atomic<bool>* stop)
        {
            double ePre = 0.0;
            for (int t = a; t < a + w; ++t) ePre += (double) pre[t] * pre[t];
            double ePost = 0.0;   // Post's energy under the stretch at delay d, kept running
            for (int t = a; t < a + w; ++t) ePost += (double) post[t] * post[t];
            int best = -1;
            double bestM = kMinMatch;
            for (int d = 0; d <= limit; ++d)
            {
                if (stop != nullptr && stop->load (std::memory_order_relaxed)) return -1;
                if (d > 0)
                {
                    const double in = post[a + w + d - 1], out = post[a + d - 1];
                    ePost += in * in - out * out;
                }
                const double den = std::sqrt (ePre * std::max (ePost, 0.0));
                if (! (den > 0.0)) continue;
                double c = 0.0;
                for (int t = a; t < a + w; ++t) c += (double) pre[t] * post[t + d];
                const double m = std::abs (c) / den;
                if (m > bestM) { bestM = m; best = d; }
            }
            return best;
        }

        // Pre's w samples from `a` don't match themselves anywhere from a
        // quarter period to 1.5 periods on (normalised, over where they
        // overlap): the mark is in them. A plain tone matches itself near a
        // whole period on, and inverted near half a period on; the marked
        // stretch at most about 0.65 (StepMark.h's layout, half a period on).
        inline bool holdsMark (const float* x, int a, int w, double period)
        {
            const int from = std::max (1, (int) std::ceil (period / 4.0));
            const int to   = std::min (w - 1, (int) std::ceil (1.5 * period));
            if (from > to) return false;
            for (int sh = from; sh <= to; ++sh)
            {
                double c = 0.0, e0 = 0.0, e1 = 0.0;
                for (int t = a; t + sh < a + w; ++t)
                {
                    c  += (double) x[t] * x[t + sh];
                    e0 += (double) x[t] * x[t];
                    e1 += (double) x[t + sh] * x[t + sh];
                }
                const double den = std::sqrt (e0 * e1);
                if (! (den > 0.0) || std::abs (c) / den >= kMarkMaxSelfMatch) return false;
            }
            return true;
        }

        // The delay from the mark before the edge at `e` (StepMark.h), up to
        // `limit`; -1 if Pre's stretch holds no mark, Post's runs past the
        // window, or none matches.
        inline int markLag (const float* pre, const float* post, int n, int e, double period, double sampleRate,
                            int limit, const std::atomic<bool>* stop)
        {
            const int a = e - (int) std::lround (stepmark::footprint (period / sampleRate) * sampleRate);
            const int b = e - (int) std::lround (stepmark::kGuardMs * 1.0e-3 * sampleRate);
            if (a < 0 || b <= a || b + limit > n || ! holdsMark (pre, a, b - a, period)) return -1;
            return bestMatch (pre, post, a, b - a, limit, stop);
        }

        // The delay from the edge at `e` itself: the quiet tone before it and
        // its first loud period; -1 if Post's stretch runs past the window,
        // or none matches.
        inline int edgeLag (const float* pre, const float* post, int n, int e, int quiet, int period, int limit,
                            const std::atomic<bool>* stop)
        {
            const int a = e - quiet, w = quiet + period;
            if (a + w + limit > n) return -1;
            return bestMatch (pre, post, a, w, limit, stop);
        }
    }

    inline int stepLag (const float* pre, const float* post, int n, double sampleRate, double toneHz,
                        const std::atomic<bool>* stop = nullptr)
    {
        if (! (sampleRate > 0.0) || ! (toneHz > 0.0) || n <= 0) return -1;
        const int maxLag = (int) std::lround (kMaxLagMs * 1.0e-3 * sampleRate);
        const int period = std::max (1, (int) std::lround (sampleRate / toneHz));
        const int quiet  = std::max (2 * period, (int) std::lround (step::kQuietMs * 1.0e-3 * sampleRate));
        if (period > step::kMaxPeriodMs * 1.0e-3 * sampleRate) return -1;

        // Post holds audio up to a search older than Pre's: an edge is timed
        // only where a rise a search either side of it (and its mark) would
        // be in Pre's window, to be seen.
        const int before = maxLag + period + std::max (quiet, (int) std::lround (stepmark::footprint (1.0 / toneHz) * sampleRate));
        const int after  = maxLag + 2 * period;
        const auto edges = step::risingEdges (pre, n, quiet, period);
        std::vector<int> found;
        for (size_t k = 0; k < edges.size() && (int) found.size() < step::kMaxEdges; ++k)
        {
            const int e = edges[k];
            if (e < before || e + after > n) continue;
            // The step's last or next edge within reach: the delay is only
            // known to a whole cycle, and a cycle short would read as right
            // as the truth.
            if (k > 0 && e - edges[k - 1] <= maxLag + period) return -1;
            if (k + 1 < edges.size() && edges[k + 1] - e <= maxLag + period) return -1;
            int d = step::markLag (pre, post, n, e, sampleRate / toneHz, sampleRate, maxLag, stop);
            if (d < 0) d = step::edgeLag (pre, post, n, e, quiet, period, maxLag, stop);
            if (d >= 0) found.push_back (d);
        }
        if (stop != nullptr && stop->load (std::memory_order_relaxed)) return -1;
        if (found.empty()) return -1;
        std::nth_element (found.begin(), found.begin() + (long) (found.size() / 2), found.end());
        return found[found.size() / 2];
    }

    //==========================================================================
    // Which lag to line Pre up with, given estimateLag's answers over time.
    //
    // On a plugin that shifts phase (an EQ) the estimates scatter around the
    // true delay, mostly to one side of it (a filter's group delay adds
    // delay), while the true delay stays the most common answer. Every view
    // that compares Pre with Post, the null above all (it restarts its
    // average on any change), needs one steady lag there. So the held lag is
    // the most common of the last kWindowEstimates estimates, and it moves only:
    //   - on a jump: kConfirmEstimates estimates in a row more than kJumpMs
    //     from the held lag, and within kJumpMs of each other. A stray
    //     estimate or two, e.g. from a window straddling a plugin swap, is
    //     not enough. It moves to their median and the window restarts from
    //     them, so a plugin swapped, or its latency changed, is followed in
    //     under two seconds.
    //   - to a new most common value: one seen at least kModeMinCount times
    //     in the window and kModeMargin times more often than the held lag.
    //     Within kNearMs of the held lag, only once the held lag itself has
    //     become rare (seen at most kNearHeldMax times in the window): a
    //     filter that scatters the estimates evenly over a fraction of a
    //     millisecond (a high-pass) mustn't move it from one common value to
    //     the next, but a held lag the estimates no longer give (a first
    //     estimate, or a jump's median, that landed off the true delay) must
    //     move. Off-centre locks correct within seconds, a small real change
    //     within about eight.
    // The first estimate is held as it is until the window says otherwise.
    // The bands are times, not counts of samples: a filter's phase spreads
    // the estimates over the same fraction of a millisecond at any rate.
    //==========================================================================
    class LagHold
    {
    public:
        static constexpr double kJumpMs           = 1.0;   // 48 samples at 48 kHz; wider than an EQ's scatter
        static constexpr int    kConfirmEstimates = 3;     // a jump in ~1.5 s (kLagEstimateIntervalMs each)
        static constexpr int    kWindowEstimates  = 16;    // ~8 s
        static constexpr int    kModeMinCount     = 4;
        static constexpr int    kModeMargin       = 3;
        static constexpr double kNearMs           = 0.3;   // 14 samples at 48 kHz; a high-pass scatters about this far
        static constexpr int    kNearHeldMax      = 1;

        explicit LagHold (double sampleRate)
            : m_jump (toSamples (kJumpMs, sampleRate)), m_near (toSamples (kNearMs, sampleRate)) {}

        int jumpSamples() const { return m_jump; }
        int nearSamples() const { return m_near; }

        // Feed one estimate (>= 0); returns the held lag.
        int offer (int estimate)
        {
            if (m_held < 0) m_held = estimate;
            if (confirmsJump (estimate))
            {
                m_count = 0;
                for (int i = 0; i < m_runLen; ++i) remember (m_run[(size_t) i]);
                auto run = m_run;
                std::nth_element (run.begin(), run.begin() + m_runLen / 2, run.begin() + m_runLen);
                m_held   = run[(size_t) m_runLen / 2];
                m_runLen = 0;
                return m_held;
            }
            remember (estimate);
            followMode();
            return m_held;
        }

    private:
        static int toSamples (double ms, double sampleRate)
        {
            return std::max (1, (int) std::lround (ms * 1.0e-3 * sampleRate));
        }

        // Tracks the run of estimates outside the jump band; true once it confirms.
        bool confirmsJump (int estimate)
        {
            if (std::abs (estimate - m_held) <= m_jump) { m_runLen = 0; return false; }
            if (m_runLen > 0 && std::abs (estimate - m_run[(size_t) m_runLen - 1]) > m_jump) m_runLen = 0;
            m_run[(size_t) m_runLen++] = estimate;
            return m_runLen >= kConfirmEstimates;
        }

        void remember (int estimate)
        {
            if (m_count == kWindowEstimates) std::copy (m_window.begin() + 1, m_window.end(), m_window.begin());
            else ++m_count;
            m_window[(size_t) m_count - 1] = estimate;
        }

        int occurrences (int value) const
        {
            return (int) std::count (m_window.begin(), m_window.begin() + m_count, value);
        }

        void followMode()
        {
            int best = m_held, bestCount = occurrences (m_held);
            const int heldCount = bestCount;
            for (int i = m_count - 1; i >= 0; --i)   // newest first: a tie goes to the newer value
            {
                const int c = occurrences (m_window[(size_t) i]);
                if (c > bestCount) { best = m_window[(size_t) i]; bestCount = c; }
            }
            const bool smallMove = std::abs (best - m_held) <= m_near;
            if (bestCount >= kModeMinCount && bestCount >= heldCount + kModeMargin
                && (! smallMove || heldCount <= kNearHeldMax))
                m_held = best;
        }

        int m_jump, m_near;
        int m_held = -1;
        std::array<int, kWindowEstimates>  m_window {};
        int m_count = 0;
        std::array<int, kConfirmEstimates> m_run {};
        int m_runLen = 0;
    };
}
