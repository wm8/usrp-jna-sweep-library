//
// Created by petya on 06.01.2026.
//

#ifndef USRP_READER_USRP_SWEEP_PLAN_H
#define USRP_READER_USRP_SWEEP_PLAN_H


#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

struct SweepStep {
    double center_hz;
    size_t ks_begin; // inclusive, in fftshifted index space
    size_t ks_end;   // exclusive
    bool drop_first_bin = false;
};

struct SweepPlan {
    double df_hz;        // Hz/bin
    double usable_bw_hz;
    double guard_hz;
    size_t nfft;
    std::vector<SweepStep> steps;
};

size_t clamp_szt(long long v, size_t lo, size_t hi);

long long freq_to_ks(double f_hz, double center_hz, double df_hz, size_t nfft);

SweepPlan build_sweep_plan(double f_start_hz,
                                  double f_stop_hz,
                                  double rate_hz,
                                  size_t nfft,
                                  double guard_hz,
                                  double step_hz /*0 => default*/);



#endif //USRP_READER_USRP_SWEEP_PLAN_H