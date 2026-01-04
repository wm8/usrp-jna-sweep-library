#include <uhd/usrp/multi_usrp.hpp>
#include <uhd/types/stream_cmd.hpp>
#include <uhd/types/tune_request.hpp>
#include <uhd/utils/thread_priority.hpp>

#include <chrono>
#include <complex>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

static volatile bool g_stop = false;
static void sigint_handler(int) { g_stop = true; }

struct RxConfig {
    std::string args = "";
    double rate_hz = 56e6;     // попробуй 56e6, если USB/ПК тянут
    double bw_hz   = 56e6;     // можно поставить 50e6, если хочешь "чище" края
    double gain_db = 30.0;
    size_t channel = 0;
};

// Утилита: прочитать и выбросить N сэмплов (после tune), чтобы не смешивать старую частоту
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
            // просто пробуем дальше
            continue;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
            // если overflow, часть данных потеряна — для discard это не критично
            continue;
        } else {
            std::cerr << "RX error during discard: " << md.strerror() << "\n";
            break;
        }
    }
}

// Утилита: прочитать ровно N сэмплов (для одного шага измерения)
static bool read_exact_samples(uhd::rx_streamer::sptr rx_stream,
                               std::vector<std::complex<float>>& buff,
                               size_t total_needed)
{
    size_t received = 0;
    while (received < total_needed && !g_stop) {
        uhd::rx_metadata_t md;
        const size_t want = std::min(buff.size(), total_needed - received);
        const size_t got = rx_stream->recv(buff.data(), want, md, 0.5, false);

        if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_NONE) {
            received += got;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_TIMEOUT) {
            std::cerr << "Timeout\n";
            return false;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
            std::cerr << "Overflow\n";
            // для измерения времени лучше считать это неуспехом (поток не успевает)
            return false;
        } else {
            std::cerr << "RX error: " << md.strerror() << "\n";
            return false;
        }
    }
    return received == total_needed;
}

int main() {
    std::signal(SIGINT, sigint_handler);
    uhd::set_thread_priority_safe();

    RxConfig cfg;

    // Пример центров для покрытия 70–300 при usable ~50 MHz:
    std::vector<double> centers_hz = {
        95e6, 145e6, 195e6, 245e6, 295e6
    };

    // Параметры "сколько читаем на каждом центре"
    const size_t NFFT = 8192;     // размер окна под FFT (пока FFT не считаем, просто измеряем)
    const size_t M = 1;           // сколько окон NFFT читаем на шаг (если хочешь "усреднение", ставь 10-30)
    const size_t samples_per_step = NFFT * M;

    // Сколько сэмплов выбрасываем после tune (эквивалент "settle")
    // Пример: выбросить ~2 мс данных:
    const double discard_ms = 2.0;
    const size_t discard_samps = static_cast<size_t>(cfg.rate_hz * (discard_ms / 1000.0));

    std::cout << "Creating USRP with args: '" << cfg.args << "'\n";
    auto usrp = uhd::usrp::multi_usrp::make(cfg.args);

    usrp->set_rx_rate(cfg.rate_hz, cfg.channel);
    if (cfg.bw_hz > 0) usrp->set_rx_bandwidth(cfg.bw_hz, cfg.channel);
    usrp->set_rx_gain(cfg.gain_db, cfg.channel);

    std::cout << "Actual RX rate: " << usrp->get_rx_rate(cfg.channel) << " Hz\n";

    // Стример
    uhd::stream_args_t stream_args("fc32");
    stream_args.channels = {cfg.channel};
    auto rx_stream = usrp->get_rx_stream(stream_args);

    // Старт непрерывного стрима
    uhd::stream_cmd_t cmd(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS);
    cmd.stream_now = true;
    rx_stream->issue_stream_cmd(cmd);

    // Буфер для recv
    const size_t samps_per_call = 8192;
    std::vector<std::complex<float>> buff(samps_per_call);

    using clock = std::chrono::steady_clock;
    auto sweep_start = clock::now();

    std::cout << "Measuring one sweep over " << centers_hz.size() << " centers...\n";
    std::cout << "Per-step capture: " << samples_per_step
              << " samples (" << (1000.0 * samples_per_step / cfg.rate_hz) << " ms of RF time)\n";
    std::cout << "Per-step discard: " << discard_samps
              << " samples (" << discard_ms << " ms)\n\n";

    for (size_t i = 0; i < centers_hz.size() && !g_stop; i++) {
        const double center = centers_hz[i];

        auto step_start = clock::now();

        // Tune
        usrp->set_rx_freq(uhd::tune_request_t(center), cfg.channel);

        // Вместо sleep лучше "промыть" поток:
        discard_samples(rx_stream, buff, discard_samps);

        // Захват данных (как будто под FFT/усреднение)
        const bool ok = read_exact_samples(rx_stream, buff, samples_per_step);

        auto step_end = clock::now();
        const double step_ms = std::chrono::duration<double, std::milli>(step_end - step_start).count();

        std::cout << "Step " << i
                  << " center=" << (center / 1e6) << " MHz"
                  << " -> " << (ok ? "OK" : "FAIL")
                  << ", time=" << step_ms << " ms\n";

        //if (!ok) {
        //    std::cout << "Stopping early due to RX issues (timeout/overflow).\n";
        //    break;
        //}
    }

    auto sweep_end = clock::now();
    const double sweep_ms = std::chrono::duration<double, std::milli>(sweep_end - sweep_start).count();

    // Остановка потока
    uhd::stream_cmd_t stop_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    rx_stream->issue_stream_cmd(stop_cmd);

    std::cout << "\nSweep time: " << sweep_ms << " ms\n";
    std::cout << "Approx lines/sec (fullband): " << (sweep_ms > 0 ? 1000.0 / sweep_ms : 0.0) << "\n";
    return 0;
}