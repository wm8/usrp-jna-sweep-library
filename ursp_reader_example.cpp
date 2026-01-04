#include <uhd/usrp/multi_usrp.hpp>
#include <uhd/types/stream_cmd.hpp>
#include <uhd/types/tune_request.hpp>
#include <uhd/utils/thread_priority.hpp>

#include <complex>
#include <csignal>
#include <iostream>
#include <string>
#include <vector>

static volatile bool g_stop = false;

static void sigint_handler(int) {
    g_stop = true;
}

struct RxConfig {
    std::string args = "";     // например: "type=b200" или "serial=XXXX"
    double rate_hz   = 2e6;
    double freq_hz   = 100e6;
    double bw_hz     = 2e6;    // можно 0 -> оставить по умолчанию
    double gain_db   = 30.0;
    size_t channel   = 0;      // B210: 0 или 1
};

int main(int argc, char** argv) {
    std::signal(SIGINT, sigint_handler);

    RxConfig cfg;
    // Для старта можно не парсить argv, а захардкодить параметры.
    // cfg.args = "type=b200";
    cfg.rate_hz = 2e6;
    cfg.freq_hz = 100e6;
    cfg.bw_hz   = 2e6;
    cfg.gain_db = 30.0;

    // (Опционально) повысить приоритет потока, чтобы реже ловить overflow
    uhd::set_thread_priority_safe();

    std::cout << "Creating USRP with args: '" << cfg.args << "'\n";
    auto usrp = uhd::usrp::multi_usrp::make(cfg.args);

    // Настройка приёмника
    usrp->set_rx_rate(cfg.rate_hz, cfg.channel);
    if (cfg.bw_hz > 0) usrp->set_rx_bandwidth(cfg.bw_hz, cfg.channel);
    usrp->set_rx_gain(cfg.gain_db, cfg.channel);
    usrp->set_rx_freq(uhd::tune_request_t(cfg.freq_hz), cfg.channel);

    std::cout << "Actual RX rate: " << usrp->get_rx_rate(cfg.channel) << " Hz\n";
    std::cout << "Actual RX freq: " << usrp->get_rx_freq(cfg.channel) << " Hz\n";

    // Настройка стримера (host data type = fc32)
    uhd::stream_args_t stream_args("fc32");
    stream_args.channels = {cfg.channel};
    auto rx_stream = usrp->get_rx_stream(stream_args);

    // Запуск непрерывного стриминга: UHD обычно требует stream_cmd для старта :contentReference[oaicite:3]{index=3}
    uhd::stream_cmd_t cmd(uhd::stream_cmd_t::STREAM_MODE_START_CONTINUOUS);
    cmd.stream_now = true;
    rx_stream->issue_stream_cmd(cmd);

    const size_t samps_per_call = 8192;  // можно увеличить для меньшего overhead
    std::vector<std::complex<float>> buff(samps_per_call);

    size_t total_samps = 0;
    size_t overflow_cnt = 0;
    size_t timeout_cnt  = 0;
    size_t other_err_cnt = 0;

    std::cout << "Streaming... press Ctrl+C to stop.\n";

    while (!g_stop) {
        uhd::rx_metadata_t md;
        // timeout задаёт максимум ожидания, если данных нет
        const double timeout_sec = 0.5;

        const size_t num_rx = rx_stream->recv(buff.data(), buff.size(), md, timeout_sec, false);

        if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_NONE) {
            total_samps += num_rx;

            // TODO: здесь ты обычно кладёшь buff[0..num_rx) в очередь DSP,
            // либо сразу собираешь окно NFFT для waterfall.

        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_TIMEOUT) {
            timeout_cnt++;
            // Обычно просто продолжают цикл
            continue;
        } else if (md.error_code == uhd::rx_metadata_t::ERROR_CODE_OVERFLOW) {
            overflow_cnt++;
            // Данные потерялись (не успел читать/обрабатывать).
            // Можно продолжать, но waterfall по времени будет с "дырками".
            continue;
        } else {
            other_err_cnt++;
            std::cerr << "RX error: " << md.strerror() << "\n";
        }
    }

    // Остановка потока
    uhd::stream_cmd_t stop_cmd(uhd::stream_cmd_t::STREAM_MODE_STOP_CONTINUOUS);
    rx_stream->issue_stream_cmd(stop_cmd);

    std::cout << "\nStopped.\n";
    std::cout << "Total samples:  " << total_samps << "\n";
    std::cout << "Overflows:      " << overflow_cnt << "\n";
    std::cout << "Timeouts:       " << timeout_cnt << "\n";
    std::cout << "Other errors:   " << other_err_cnt << "\n";

    return 0;
}