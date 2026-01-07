#include "usrp_sweep.h"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>
#include <mutex>
#include <fstream>
#include <iostream>
#include <uhd/usrp/multi_usrp.hpp>
#include <uhd/types/stream_cmd.hpp>
#include <uhd/types/tune_request.hpp>
#include <uhd/utils/thread_priority.hpp>

#include <fftw3.h>

#include <chrono>
#include <cmath>
#include <complex>
#include <csignal>
#include <iostream>
#include <string>
#include <vector>

# define M_PI		3.14159265358979323846	/* pi */

static std::atomic<bool> g_running{false};
static usrp_fft_power_callback_t g_cb = nullptr;

// Optional: store last params (useful later when connecting UHD)
struct Params {
    int32_t freq_min{};
    int32_t freq_max{};
    int32_t fft_bin_width{};
    int32_t num_samples{};
    int32_t lna_gain{};
    int32_t vga_gain{};
    int32_t antennaPowerEnable{};
    int32_t enableAntennaLNA{};
    std::string serial;
};

static std::mutex g_params_mtx;
static Params g_params;


extern "C" void ADDCALL usrp_sweep_lib_init(void) {
    // Placeholder: later init UHD, set logging, etc.
    std::cout << "[C++] Initializing library" << std::endl;
}

static void worker_loop() {
    // Example: build a fake spectrum periodically
    const int bins = 8192;
    std::vector<double> freqStart(bins);
    std::vector<float> power(bins);

    while (g_running.load(std::memory_order_relaxed)) {
        // Fill arrays with something deterministic
        // freqStart: start frequency per bin (just an example)
        // power: fake power curve
        Params p;
        {
            std::lock_guard<std::mutex> lk(g_params_mtx);
            p = g_params;
        }

        double start_hz = (double)p.freq_min * 1e6;
        double bin_hz   = (double)p.fft_bin_width; // interpret as Hz or keep as given
        if (bin_hz <= 0) bin_hz = 1.0;

        for (int i = 0; i < bins; i++) {
            freqStart[i] = start_hz + i * bin_hz;
            power[i] = -60.0f; // noise floor


        }

        // Put a “peak” in the middle so you can see something
        power[bins / 2] = -20.0f;

        // Call callback if present
        if (g_cb) {
            g_cb(
                /*full_sweep_done*/ 1,
                /*bins*/ bins,
                /*freqStart*/ freqStart.data(),
                /*fft_bin_Hz*/ (float)bin_hz,
                /*powerdBm*/ power.data()
            );
        }

        // Slow it down (avoid spamming Java)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

extern "C" int ADDCALL usrp_sweep_lib_start(
    usrp_fft_power_callback_t cb,
    int32_t freq_min,
    int32_t freq_max,
    int32_t fft_bin_width,
    int32_t num_samples,
    int32_t lna_gain,
    int32_t vga_gain,
    int32_t antennaPowerEnable,
    int32_t enableAntennaLNA,
    const char* serial_number
) {
    std::cout << "[C++] Starting usrp_sweep_lib " << "\n";
    // Only one instance supported
    if (g_running.load()) {
        return 1; // already running
    }
    g_cb = cb;

    {
        std::lock_guard<std::mutex> lk(g_params_mtx);
        g_params.freq_min = freq_min;
        g_params.freq_max = freq_max;
        g_params.fft_bin_width = fft_bin_width;
        g_params.num_samples = num_samples;
        g_params.lna_gain = lna_gain;
        g_params.vga_gain = vga_gain;
        g_params.antennaPowerEnable = antennaPowerEnable;
        g_params.enableAntennaLNA = enableAntennaLNA;
        g_params.serial = (serial_number ? serial_number : "");
    }

    g_running.store(true);
    worker_loop();
    return 0;
}

extern "C" void ADDCALL usrp_sweep_lib_stop(void) {
    std::cout << "[C++] Stopping usrp_sweep_lib " << "\n";
    if (!g_running.load()) return;

    g_running.store(false);
    g_cb = nullptr;
    std::cout << "[C++] Stopped" << "\n";
}

extern "C" void ADDCALL usrp_sweep_lib_unload(void) {

    std::cout << "[C++] Unload" << std::endl;
    usrp_sweep_lib_stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::cout << "[C++] Unloaded" << std::endl;
}
