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

static volatile bool g_stop = false;
static void sigint_handler(int) { g_stop = true; }

struct RxConfig {
    std::string args = "";
    double rate_hz = 56e6;
    double bw_hz   = 56e6;
    double gain_db = 30.0;
    size_t channel = 0;
};

static void discard_samples(uhd::rx_streamer::sptr rx_stream,
                            std::vector<std::complex<float>>& buff,
                            size_t num_to_discard)
{
    size_t discarded = 0;
    while (discarded < num_to_discard && !g_stop) {
        uhd::rx_metadata_t md;
        const size_t want = std::min(buff.size(), num_to_discard - discarded);
        const size_t got = rx_stream->recv(buff.data(), want, md, 0.5, false);

        if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_NONE) {
            discarded += got;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_TIMEOUT) {
            continue;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
            // для discard не страшно
            continue;
        } else {
            std::cerr << "RX error during discard: " << md.strerror() << "\n";
            break;
        }
    }
}

// Захватить ровно N сэмплов в out[]
static bool capture_window(uhd::rx_streamer::sptr rx_stream,
                           std::vector<std::complex<float>>& tmp_buff,
                           std::vector<std::complex<float>>& out,
                           size_t N)
{
    out.resize(N);
    size_t filled = 0;

    while (filled < N && !g_stop) {
        uhd::rx_metadata_t md;
        const size_t want = std::min(tmp_buff.size(), N - filled);
        const size_t got = rx_stream->recv(tmp_buff.data(), want, md, 0.5, false);

        if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_NONE) {
            std::copy(tmp_buff.begin(), tmp_buff.begin() + got, out.begin() + filled);
            filled += got;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_TIMEOUT) {
            std::cerr << "Timeout\n";
            return false;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
            std::cerr << "Overflow\n";
            return false; // в твоих условиях USB2 это будет часто
        } else {
            std::cerr << "RX error: " << md.strerror() << "\n";
            return false;
        }
    }
    return filled == N;
}
std::pair<size_t,size_t> band_view(const std::vector<double>& freq,
                                   double f_min_hz,
                                   double f_max_hz)
{
    auto it_lo = std::lower_bound(freq.begin(), freq.end(), f_min_hz);
    auto it_hi = std::upper_bound(freq.begin(), freq.end(), f_max_hz); // включительно

    size_t lo = size_t(it_lo - freq.begin());
    size_t hi = size_t(it_hi - freq.begin());
    return {lo, hi}; // use [lo, hi)
}

int main() {
    std::signal(SIGINT, sigint_handler);
    uhd::set_thread_priority_safe();

    RxConfig cfg;

    std::vector<double> centers_hz = {95e6, 145e6, 195e6, 245e6, 295e6};

    const size_t NFFT = 4096;
    const size_t M = 1; // пока без усреднения
    const double usable_bw = 50e6; // берём только центральные 50 МГц
    const double discard_ms = 2.0;
    const size_t discard_samps = static_cast<size_t>(cfg.rate_hz * (discard_ms / 1000.0));

    // ==== FFTW подготовка ====
    std::vector<float> hann(NFFT);
    for (size_t n = 0; n < NFFT; n++) {
        hann[n] = 0.5f * (1.0f - std::cos(2.0 * M_PI * double(n) / double(NFFT - 1)));
    }

    std::vector<std::complex<float>> fft_in(NFFT);
    std::vector<std::complex<float>> fft_out(NFFT);

    auto plan = fftwf_plan_dft_1d(
        int(NFFT),
        reinterpret_cast<fftwf_complex*>(fft_in.data()),
        reinterpret_cast<fftwf_complex*>(fft_out.data()),
        FFTW_FORWARD,
        FFTW_MEASURE
    );

    const double df = cfg.rate_hz / double(NFFT); // Hz/bin
    const size_t bins_half = static_cast<size_t>((usable_bw / 2.0) / df);
    const size_t ks0 = (NFFT / 2) - bins_half;
    const size_t ks1 = (NFFT / 2) + bins_half;

    std::cout << "df = " << df << " Hz/bin\n";
    std::cout << "Using bins [" << ks0 << ", " << ks1 << ") => "
              << (ks1 - ks0) << " bins per step\n";

    // ==== USRP ====
    std::cout << "Creating USRP with args: '" << cfg.args << "'\n";
    auto usrp = uhd::usrp::multi_usrp::make(cfg.args);

    usrp->set_rx_rate(cfg.rate_hz, cfg.channel);
    if (cfg.bw_hz > 0) usrp->set_rx_bandwidth(cfg.bw_hz, cfg.channel);
    usrp->set_rx_gain(cfg.gain_db, cfg.channel);

    std::cout << "Actual RX rate: " << usrp->get_rx_rate(cfg.channel) << " Hz\n";

    uhd::stream_args_t stream_args("fc32");
    stream_args.channels = {cfg.channel};
    auto rx_stream = usrp->get_rx_stream(stream_args);

    uhd::stream_cmd_t cmd(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS);
    cmd.stream_now = true;
    rx_stream->issue_stream_cmd(cmd);

    // tmp буфер для recv (можно больше)
    std::vector<std::complex<float>> tmp_buff(NFFT);

    // ===== один sweep: собираем одну строку full-band =====
    std::vector<float> fullband_line_db;
    std::vector<double> fullband_freq_hz;
    std::vector<std::complex<float>> window;

    for (size_t ci = 0; ci < centers_hz.size() && !g_stop; ci++) {
        const double center = centers_hz[ci];

        // Tune
        usrp->set_rx_freq(uhd::tune_request_t(center), cfg.channel);

        // Discard переходных
        discard_samples(rx_stream, tmp_buff, discard_samps);

        // Накопление мощности (для M усреднений)
        std::vector<float> p_sum(NFFT, 0.0f);

        for (size_t m = 0; m < M; m++) {
            if (!capture_window(rx_stream, tmp_buff, window, NFFT)) {
                std::cerr << "Capture failed at center=" << (center/1e6) << " MHz\n";
                goto done;
            }

            // Окно + подготовка входа FFT
            for (size_t n = 0; n < NFFT; n++) {
                fft_in[n] = window[n] * hann[n];
            }

            fftwf_execute(plan);

            // Мощность (без fftshift пока — суммируем в “несдвинутых” индексах)
            for (size_t k = 0; k < NFFT; k++) {
                const float re = fft_out[k].real();
                const float im = fft_out[k].imag();
                p_sum[k] += (re*re + im*im);
            }
        }

        // Превращаем в dB и берём только центральные бины после fftshift
        // ks — индекс ПОСЛЕ fftshift (0..NFFT-1), 0 => -fs/2, NFFT/2 => 0 Hz
        const float eps = 1e-12f;

        // Чтобы избежать дубля на стыке, можно у всех шагов кроме первого выкинуть 1-й бин
        size_t local_start = ks0;
        if (ci > 0) local_start += 1;

        for (size_t ks = local_start; ks < ks1; ks++) {
            // обратный shift: unshifted k = (ks + NFFT/2) % NFFT
            const size_t k = (ks + (NFFT/2)) % NFFT;

            const float p_avg = p_sum[k] / float(M);
            const float db = 10.0f * std::log10(p_avg + eps);
            const double f_hz = center + (double(ks) - double(NFFT)/2.0) * df;

            fullband_line_db.push_back(db);
            fullband_freq_hz.push_back(f_hz);
        }

        std::cout << "Center " << (center/1e6) << " MHz -> appended "
                  << (ks1 - local_start) << " bins, fullband now "
                  << fullband_line_db.size() << " bins\n";
    }

done:
    // остановка стрима
    uhd::stream_cmd_t stop_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    rx_stream->issue_stream_cmd(stop_cmd);

    fftwf_destroy_plan(plan);

    std::cout << "\nFullband line bins: " << fullband_line_db.size() << "\n";
    if (!fullband_line_db.empty()) {
        std::cout << "First 10 dB values: ";
        for (size_t i = 0; i < std::min<size_t>(10, fullband_line_db.size()); i++) {
            std::cout << fullband_line_db[i] << " ";
        }
        std::cout << "\n";
    }

    return 0;
}