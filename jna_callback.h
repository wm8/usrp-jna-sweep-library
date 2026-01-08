//
// Created by petya on 07.01.2026.
//

#ifndef USRP_READER_JNA_CALLBACK_H
#define USRP_READER_JNA_CALLBACK_H


#ifdef _WIN32
  #ifdef ADD_EXPORTS
    #define ADDAPI __declspec(dllexport)
  #else
    #define ADDAPI __declspec(dllimport)
  #endif
  #define ADDCALL __cdecl
#else
  #define ADDAPI
  #define ADDCALL
#endif

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
    // Callback signature compatible with your Java Callback.apply(...)
    typedef void (ADDCALL *usrp_fft_power_callback_t)(
        uint8_t full_sweep_done,
        int32_t bins,
        double* freqStart,     // array of size=bins
        float fft_bin_Hz,
        float* powerdBm        // array of size=bins
    );

#ifdef __cplusplus
}
#endif

#endif //USRP_READER_JNA_CALLBACK_H