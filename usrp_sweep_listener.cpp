//
// Created by petya on 06.01.2026.
//

#include "usrp_sweep_listener.h"
#include <uhd/version.hpp>
#include <cstdlib>
# define M_PI		3.14159265358979323846	/* pi */
const size_t M = 1; // пока без усреднения
double prev_center = std::numeric_limits<double>::quiet_NaN();


std::atomic_bool g_stop{false};
static std::shared_ptr<uhd::usrp::multi_usrp> usrp;



#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <atomic>

#pragma comment(lib, "Dbghelp.lib")

static std::atomic<bool> g_installed{false};

static LONG WINAPI VectoredHandler(PEXCEPTION_POINTERS ep)
{
    CreateDirectoryW(L"C:\\temp", nullptr);

    HANDLE hFile = CreateFileW(
        L"C:\\temp\\usrp_sweep_crash.dmp",
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{};
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ep;
        mei.ClientPointers = FALSE;

        MiniDumpWriteDump(
            GetCurrentProcess(),
            GetCurrentProcessId(),
            hFile,
            MiniDumpWithFullMemory,
            &mei,
            nullptr,
            nullptr
        );

        CloseHandle(hFile);
    }

    // Дальше пусть процесс падает как обычно — но дамп уже сохранён
    return EXCEPTION_CONTINUE_SEARCH;
}

extern "C" __declspec(dllexport)
void install_crash_dump_handler()
{
    if (g_installed.exchange(true)) return;
    AddVectoredExceptionHandler(1, VectoredHandler);
}
#endif

int init_sweep_listener() {
#ifdef _WIN32
    //install_crash_dump_handler();
#endif
    _putenv("UHD_LOG_LEVEL=off");
    _putenv("UHD_LOG_CONSOLE_LEVEL=off");
    _putenv("UHD_LOG_FILE_LEVEL=off");
    //uhd::set_thread_priority_safe();
    std::cout << "UHD version: " << uhd::get_version_string() << "\n";
    std::cout << "Creating USRP...\n";
    try {
        usrp = uhd::usrp::multi_usrp::make(cfg.args);
    } catch (const std::exception& e) {
        std::cerr << "[C++] Error loading usrp module" << std::endl;
        std::cerr << e.what() << std::endl;
        std::string msg = e.what();
        if (msg.find("No device") != std::string::npos) {
            return -1;
        }
        return -2;
    }
    return 0;
}

void discard_samples(uhd::rx_streamer::sptr rx_stream, std::vector<std::complex<float>>& buff, size_t num_to_discard) {
    size_t discarded = 0;
    while (discarded < num_to_discard && !g_stop.load()) {
        uhd::rx_metadata_t md;
        const size_t want = (buff.size()< num_to_discard - discarded)? buff.size() : num_to_discard - discarded;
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

bool capture_window(uhd::rx_streamer::sptr rx_stream, std::vector<std::complex<float>>& tmp_buff, std::vector<std::complex<float>>& out, size_t N)
{
    out.resize(N);
    size_t filled = 0;

    while (filled < N && !g_stop.load()) {
        uhd::rx_metadata_t md;
        const size_t want = (tmp_buff.size() < N - filled)? tmp_buff.size():  N - filled;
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
bool same_center(double a, double b) {
    return std::abs(a - b) < 0.5; // 0.5 Hz допуск
}

bool get_one_sweep(double start_hz, double end_hz, int NFFT, const double df, const size_t discard_samps, double scale2,
    std::vector<float>& hann, std::vector<std::complex<float>>& fft_in, std::vector<std::complex<float>>& fft_out,
    std::vector<std::complex<float>>& tmp_buff, std::vector<float>& p_sum, fftwf_plan& plan,
    uhd::rx_streamer::sptr& rx_stream, SweepPlan& plan_sweep, SweepData& sweep_data) {

    std::vector<std::complex<float>> window;
    //TODO: вынести в метод выше и передавать по ссылке (меньше memory allocation)


    for (size_t si = 0; si < plan_sweep.steps.size() && !g_stop.load(); si++) {
        using clock = std::chrono::steady_clock;
        auto t_sweep0 = clock::now();

        const auto& step = plan_sweep.steps[si];
        const double center = step.center_hz;
        // Check if center is not same as previous
        auto tune_time_start = clock::now();
        if (!(std::isfinite(prev_center) && same_center(step.center_hz, prev_center)))
        {
            // Tune
            usrp->set_rx_freq(uhd::tune_request_t(center), cfg.channel);

            // Discard переходных значений
            //TODO: исправить ожидание более чем ожмдаемые 2 мс (если закоментировать - работает быстрее)
            discard_samples(rx_stream, tmp_buff, discard_samps);
            prev_center = step.center_hz;
        }
        auto tune_time_end = clock::now();

        // Накопление мощности (для M усреднений)
        //TODO: вынести в метод выше и передавать по ссылке (меньше memory allocation)
        p_sum = std::vector(NFFT, 0.0f);

        for (size_t m = 0; m < M; m++) {
            if (!capture_window(rx_stream, tmp_buff, window, NFFT)) {
                std::cerr << "Capture failed at center=" << (center/1e6) << " MHz\n";
                //TODO: add error here
                return false;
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

        const float eps = 1e-20f;

        size_t ks_begin = step.ks_begin;
        if (step.drop_first_bin && ks_begin < step.ks_end) ks_begin += 1;

        for (size_t ks = ks_begin; ks < step.ks_end; ks++) {
            const size_t k = (ks + (NFFT/2)) % NFFT;

            const float p_avg = p_sum[k] / float(M);
            const float p_norm = p_avg / scale2;
            const float db = 10.0f * std::log10(p_norm + eps);
            const double f_hz = center + (double(ks) - double(NFFT)/2.0) * df;

            if (f_hz + 0.5*df < start_hz) {
                continue;
            }
            if (f_hz - 0.5*df > end_hz) {
                continue;
            }

            sweep_data.fullband_db.push_back(db);
            sweep_data.fullband_freq_hz.push_back(f_hz);
        }
        auto t_sweep1 = clock::now();
        double sweep_ms = std::chrono::duration<double, std::milli>(t_sweep1 - t_sweep0).count();
        double tune_ms = std::chrono::duration<double, std::milli>(tune_time_end - tune_time_start).count();
        std::cout << "Center " << (center/1e6) << " MHz -> appended "
            << (step.ks_end - ks_begin) << " bins, fullband now "
            << sweep_data.fullband_db.size() << " bins for " << sweep_ms << " ms (tune time: " << tune_ms << " ms)\n";
    }
    return true;
}

void start_sweep_listening(double start_hz, double end_hz, int NFFT, double gain_db, usrp_fft_power_callback_t callback)
{
    g_stop.store(false);
    double guard_hz = 3e6;
    double step_hz  = 0.0; // 0 => step = usable_bw
    const double fft_bin_width_hz = cfg.rate_hz / double(NFFT);
    const double discard_ms = 2.0;
    const size_t discard_samps = static_cast<size_t>(cfg.rate_hz * (discard_ms / 1000.0));
    prev_center = std::numeric_limits<double>::quiet_NaN();;



    std::vector<float> hann(NFFT);
    for (size_t n = 0; n < NFFT; n++) {
        hann[n] = 0.5f * (1.0f - std::cos(2.0 * M_PI * double(n) / double(NFFT - 1)));
    }

    std::vector<std::complex<float>> fft_in(NFFT);
    std::vector<std::complex<float>> fft_out(NFFT);
    fftwf_plan plan = fftwf_plan_dft_1d(
        int(NFFT),
        reinterpret_cast<fftwf_complex*>(fft_in.data()),
        reinterpret_cast<fftwf_complex*>(fft_out.data()),
        FFTW_FORWARD,
        FFTW_MEASURE
    );


    usrp->set_rx_rate(cfg.rate_hz, cfg.channel);
    if (cfg.bw_hz > 0) usrp->set_rx_bandwidth(cfg.bw_hz, cfg.channel);
    if (gain_db >= 0) {
        usrp->set_rx_gain(gain_db, cfg.channel);
    } else {
        usrp->set_rx_gain(cfg.gain_db, cfg.channel);
    }

    std::cout << "Actual RX rate: " << usrp->get_rx_rate(cfg.channel) << " Hz\n";

    uhd::stream_args_t stream_args("fc32");
    stream_args.channels = {cfg.channel};
    auto rx_stream = usrp->get_rx_stream(stream_args);

    uhd::stream_cmd_t cmd(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS);
    cmd.stream_now = true;
    rx_stream->issue_stream_cmd(cmd);

    auto plan_sweep = build_sweep_plan(start_hz, end_hz, cfg.rate_hz, NFFT, guard_hz, step_hz);

    std::cout << "Plan: " << plan_sweep.steps.size()
          << " centers, usable_bw=" << plan_sweep.usable_bw_hz/1e6 << " MHz\n";

    const size_t expected_bins = size_t(std::ceil((end_hz - start_hz) / fft_bin_width_hz)) + 4;
    SweepData sweep_data(expected_bins);
    float cg = 0.0f;
    for (float w : hann) cg += w;
    cg /= float(NFFT);

    std::vector<std::complex<float>> tmp_buff(NFFT);
    std::vector<float> p_sum(NFFT, 0.0f);

    // масштаб для мощности (поскольку ты в power: |FFT|^2)
    const float scale2 = (float(NFFT) * cg) * (float(NFFT) * cg);
    while (!g_stop.load()) {
        sweep_data.reset();
        using clock = std::chrono::steady_clock;
        auto t_sweep0 = clock::now();

        if (!get_one_sweep(start_hz, end_hz, NFFT, fft_bin_width_hz, discard_samps, scale2, hann,
            fft_in, fft_out, tmp_buff, p_sum, plan, rx_stream, plan_sweep, sweep_data)) {
            /*fftwf_destroy_plan(plan);
            return;*/
        }
        auto t_sweep1 = clock::now();
        double sweep_ms = std::chrono::duration<double, std::milli>(t_sweep1 - t_sweep0).count();
        std::cout << "Sweep total: " << sweep_ms << " ms\n";
        if (callback) {
            callback(1, sweep_data.fullband_freq_hz.size(), sweep_data.fullband_freq_hz.data(),
                fft_bin_width_hz, sweep_data.fullband_db.data());
        }
    }
    uhd::stream_cmd_t stop_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    rx_stream->issue_stream_cmd(stop_cmd);

    fftwf_destroy_plan(plan);
}

void stop_sweep_listening()
{
    std::cout << "Stopping sweep listener\n";
    g_stop.store(true);
}

