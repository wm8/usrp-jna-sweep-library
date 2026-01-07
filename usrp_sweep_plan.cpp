//
// Created by petya on 06.01.2026.
//

#include "usrp_sweep_plan.h"

size_t clamp_szt(long long v, size_t lo, size_t hi) {
    if (v < (long long)lo) return lo;
    if (v > (long long)hi) return hi;
    return (size_t)v;
}

long long freq_to_ks(double f_hz, double center_hz, double df_hz, size_t nfft) {
    // ks is fftshifted index, where ks = nfft/2 corresponds to 0 Hz
    const double ks = (f_hz - center_hz) / df_hz + double(nfft) / 2.0;
    return llround(ks);
}

SweepPlan build_sweep_plan(double f_start_hz, double f_stop_hz, double rate_hz, size_t nfft, double guard_hz,
                           double step_hz)

{
    if (f_stop_hz <= f_start_hz) throw std::runtime_error("bad band");
    if (nfft < 128) throw std::runtime_error("nfft too small");
    if (guard_hz < 0) guard_hz = 0;

    const double df = rate_hz / double(nfft);
    const double usable_bw = rate_hz - 2.0 * guard_hz;
    if (usable_bw <= 0) throw std::runtime_error("guard too large for rate");

    const double step = (step_hz > 0) ? step_hz : usable_bw;

    // usable bins window in fftshift space:
    const size_t bins_half = (size_t)std::floor((usable_bw / 2.0) / df);
    const size_t ks0 = (nfft / 2) - bins_half;
    const size_t ks1 = (nfft / 2) + bins_half; // exclusive

    SweepPlan plan;
    plan.df_hz = df;
    plan.usable_bw_hz = usable_bw;
    plan.guard_hz = guard_hz;
    plan.nfft = nfft;

    // If band fits into one usable window — single center
    if ((f_stop_hz - f_start_hz) <= usable_bw) {
        const double center = 0.5 * (f_start_hz + f_stop_hz);

        // Choose bins only for requested band (intersection with usable)
        const double win_lo = center - usable_bw / 2.0;
        const double win_hi = center + usable_bw / 2.0;

        const double seg_lo = std::max(f_start_hz, win_lo);
        const double seg_hi = std::min(f_stop_hz,  win_hi);

        long long a = freq_to_ks(seg_lo, center, df, nfft);
        long long b = freq_to_ks(seg_hi, center, df, nfft);

        size_t ks_begin = clamp_szt(a, ks0, ks1);
        size_t ks_end   = clamp_szt(b, ks0, ks1);

        if (ks_end < ks_begin) std::swap(ks_begin, ks_end);
        if (ks_end == ks_begin) ks_end = std::min(ks_begin + 1, ks1);

        plan.steps.push_back({center, ks_begin, ks_end, false});
        return plan;
    }

    // Multi-center sweep: start from left edge
    double center = f_start_hz + usable_bw / 2.0;
    bool first = true;

    while (!plan.steps.empty() ? (center - usable_bw/2.0) < f_stop_hz
                               : true) // ensure at least one iteration
    {
        const double win_lo = center - usable_bw / 2.0;
        const double win_hi = center + usable_bw / 2.0;

        const double seg_lo = std::max(f_start_hz, win_lo);
        const double seg_hi = std::min(f_stop_hz,  win_hi);

        if (seg_hi > seg_lo) {
            long long a = freq_to_ks(seg_lo, center, df, nfft);
            long long b = freq_to_ks(seg_hi, center, df, nfft);

            size_t ks_begin = clamp_szt(a, ks0, ks1);
            size_t ks_end   = clamp_szt(b, ks0, ks1);

            if (ks_end < ks_begin) std::swap(ks_begin, ks_end);
            if (ks_end == ks_begin) ks_end = std::min(ks_begin + 1, ks1);

            // avoid duplicate bin between consecutive windows (optional)
            bool drop_first_bin = !first;

            plan.steps.push_back({center, ks_begin, ks_end, drop_first_bin});
            first = false;
        }

        // Stop when right edge already covers f_stop
        if (win_hi >= f_stop_hz) break;

        center += step;
    }

    return plan;
}
