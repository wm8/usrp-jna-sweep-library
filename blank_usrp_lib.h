//
// Created by petya on 07.01.2026.
//

#ifndef USRP_READER_BLANK_USRP_LIB_H
#define USRP_READER_BLANK_USRP_LIB_H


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

    // Init (optional)
    ADDAPI int ADDCALL usrp_sweep_lib_init(void);

    // Start sweep loop (returns 0 on success, non-zero on error)
    ADDAPI int  ADDCALL usrp_sweep_lib_start(
      usrp_fft_power_callback_t callback,
      double freq_min,
      double freq_max,
      int NFFT,
      double gain_db
    );

    // Stop sweep loop
    ADDAPI void ADDCALL usrp_sweep_lib_stop(void);


    ADDAPI void ADDCALL usrp_sweep_lib_unload(void);

#ifdef __cplusplus
}
#endif


#endif //USRP_READER_BLANK_USRP_LIB_H