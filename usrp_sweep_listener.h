//
// Created by petya on 06.01.2026.
//

#ifndef USRP_READER_USRP_SWEEP_LISTENER_H
#define USRP_READER_USRP_SWEEP_LISTENER_H
#include <fftw3.h>
#include <vector>
#include <uhd/utils/thread.hpp>
#include "usrp_config.h"
#include "usrp_sweep_plan.h"
#include <uhd/types/tune_request.hpp>
#include <uhd/usrp/multi_usrp.hpp>
#include "jna_callback.h"


extern std::shared_ptr<uhd::usrp::multi_usrp> g_usrp;
extern double g_prev_center;

struct SweepData {
    std::vector<float> fullband_db;
    std::vector<double> fullband_freq_hz;

    SweepData(int expected_bins)
    {
        fullband_freq_hz.resize(expected_bins);
        fullband_db.resize(expected_bins);
    }

    void reset() {
        fullband_freq_hz.clear();
        fullband_db.clear();
    }
};

int init_sweep_listener(void);


static void discard_samples(uhd::rx_streamer::sptr rx_stream,
                            std::vector<std::complex<float>>& buff,
                            size_t num_to_discard);

// Захватить ровно N сэмплов в out[]
static bool capture_window(uhd::rx_streamer::sptr rx_stream,
                           std::vector<std::complex<float>>& tmp_buff,
                           std::vector<std::complex<float>>& out,
                           size_t N);

void start_sweep_listening(double start_hz, double end_hz, int NFFT, double gain_db, usrp_fft_power_callback_t callback);

void stop_sweep_listening();

#endif //USRP_READER_USRP_SWEEP_LISTENER_H