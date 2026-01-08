#include "usrp_sweep_lib.h"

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

#include "usrp_sweep_listener.h"

# define M_PI		3.14159265358979323846	/* pi */

static std::atomic<bool> g_running{false};

static std::mutex g_params_mtx;


extern "C" int ADDCALL usrp_sweep_lib_init(void) {
    // Placeholder: later init UHD, set logging, etc.
    std::cout << "[C++] Initializing library\n";
    int return_code = init_sweep_listener();
    std::cout << "[C++] library Initialized\n";
    return return_code;
}


extern "C" int ADDCALL usrp_sweep_lib_start(
    usrp_fft_power_callback_t callback,
    double freq_min,
    double freq_max,
    int NFFT,
    double gain_db
) {
    std::cout << "[C++] Starting usrp_sweep_lib " << "\n";
    // Only one instance supported
    if (g_running.load()) {
        return 1; // already running
    }
    g_running.store(true);
    start_sweep_listening(freq_min, freq_max, NFFT, gain_db, callback);
    return 0;
}

extern "C" void ADDCALL usrp_sweep_lib_stop(void) {
    std::cout << "[C++] Stopping usrp_sweep_lib " << "\n";
    if (!g_running.load()) return;
    stop_sweep_listening();
    g_running.store(false);
    std::cout << "[C++] Stopped" << "\n";
}

extern "C" void ADDCALL usrp_sweep_lib_unload(void) {

    std::cout << "[C++] Unload" << std::endl;
    usrp_sweep_lib_stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    std::cout << "[C++] Unloaded" << std::endl;
}
