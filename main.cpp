#include <uhd/usrp/multi_usrp.hpp>

#include <chrono>
#include <csignal>
#include <iostream>
#include <string>

#include "usrp_sweep_listener.h"


static void sigint_handler(int) { stop_sweep_listening(); }


int main() {
    std::signal(SIGINT, sigint_handler);
    init_sweep_listener();
    double start_hz = 70e6;
    double end_hz = 300e6;
    int NFFT = 4096;

    using clock = std::chrono::steady_clock;
    auto t_sweep0 = clock::now();
    start_sweep_listening(start_hz, end_hz, NFFT, 0, nullptr);

    auto t_sweep1 = clock::now();
    double sweep_ms = std::chrono::duration<double, std::milli>(t_sweep1 - t_sweep0).count();
    std::cout << "Sweep total: " << sweep_ms << " ms\n";
    /*std::cout << "\nFullband line bins: " << fullband_line_db.size() << "\n";
    if (!fullband_line_db.empty()) {
        std::cout << "First 10 dB values: ";
        for (size_t i = 0; i < std::min<size_t>(10, fullband_line_db.size()); i++) {
            std::cout << fullband_line_db[i] << " ";
        }
        std::cout << "\n";
    }*/

    return 0;
}