#pragma once


#ifndef USRP_READER_USRP_CONFIG_H
#define USRP_READER_USRP_CONFIG_H
#include <string>

struct RxConfig {
    std::string args = "";
    double rate_hz = 56e6;
    double bw_hz   = 56e6;
    double gain_db = 30.0;
    size_t channel = 0;
};

static RxConfig cfg;

#endif //USRP_READER_USRP_CONFIG_H