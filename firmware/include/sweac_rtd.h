#ifndef SWEAC_RTD_H
#define SWEAC_RTD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* AD7124-8 Rev F, pp 48, 79-93. J29: IOUT0(AIN0)->4.02k ohm
 * -> RTD_HI -> 2-wire Pt1000 -> GND. REF1 spans the 4.02k resistor;
 * AIN9/10 sample RTD_HI/GND through 1k each. External REF buffers ON
 * (resistor-derived reference, Rev F p47), AIN buffers OFF (AIN10 ~AVSS,
 * gain=1 only, Rev F pp7,10,46). NOT a lead-calibrated measurement. */
#define SWEAC_RTD_REF_OHM 4020.0
#define SWEAC_RTD_SAMPLE_MAX_AGE_MS 500u
#define SWEAC_RTD_READY_TIMEOUT_MS 750u
#define SWEAC_RTD_CAL_TIMEOUT_MS 750u

typedef enum {
    SWEAC_RTD_OK=0, SWEAC_RTD_NOT_READY, SWEAC_RTD_STALE,
    SWEAC_RTD_SPI_FAULT, SWEAC_RTD_ID_FAULT, SWEAC_RTD_CONFIG_FAULT,
    SWEAC_RTD_CAL_FAULT, SWEAC_RTD_UNQUALIFIED, SWEAC_RTD_ADC_FAULT, SWEAC_RTD_INVALID_CODE,
    SWEAC_RTD_SHORT, SWEAC_RTD_OPEN, SWEAC_RTD_OUT_OF_RANGE
} sweac_rtd_fault;
typedef struct {
    bool valid;
    sweac_rtd_fault fault;
    uint32_t code;
    uint32_t sampled_ms;
    double measured_ohm; /* includes both probe leads; no accuracy claim */
    double sensor_ohm;   /* after explicitly specified measured lead correction */
    double celsius;
} sweac_rtd_result;
typedef struct {
    double ref_ohm;        /* measured precision resistor, nominal 4020 ohm */
    double lead_ohm;       /* measured TOTAL series lead/contact ohms; default zero */
    double electrical_offset_ohm; /* known-standard AFE offset, raw ohms */
    double electrical_gain;       /* known-standard AFE scale, nominal 1 */
    unsigned gain;         /* AD7124 setup PGA: 1,2,4,...128 */
    bool bipolar;          /* offset binary if true, straight binary otherwise */
    bool calibrated;       /* ADC internal cal complete; NOT probe calibration */
    bool metrology_verified; /* real Rref, both lead ohms, electrical gain/offset,
                              * known-standard checks + integrity loaded by
                              * provisioning; false on every boot. Host model
                              * may set true for explicitly synthetic tests. */
} sweac_rtd_conversion;
/* Fit electronic gain/offset from TWO physically applied traceable resistance
 * standards at J29, using the measured on-board reference resistor. Both ADC
 * codes must come from the verified gain-1 unipolar RTD channel with no lead
 * cable between standards and terminals. Standards must span >=200 ohms.
 * Returns only numerical coefficients; does NOT assert metrology_verified,
 * verify that the standards were actually applied, or provision a record. */
bool sweac_rtd_fit_electronics(uint32_t low_code, double low_standard_ohm,
    uint32_t high_code, double high_standard_ohm, double measured_ref_ohm,
    double *electrical_gain, double *electrical_offset_ohm);
/* status bits RDY=7, ERROR=6, POR=4, CH_ACTIVE[3:0]; error flags
 * checked independently. Reject stale/status errors, 0/fullscale, low/high
 * resistance and out-of-temperature-range readings fail closed. */
sweac_rtd_result sweac_rtd_decode(uint32_t code,uint8_t status,
    uint32_t error,uint32_t sampled_ms, uint32_t now_ms,
    sweac_rtd_conversion calibration);

typedef struct {
    void *ctx;
    /* One bounded full-duplex transfer with CS low for the whole transaction.
     * Drivers must put CS high on either success or failure. n <= 9 bytes. */
    bool (*transfer)(void *ctx, const uint8_t *tx, uint8_t *rx, size_t n);
} sweac_rtd_spi;
typedef enum { SWEAC_RTD_OFF=0,SWEAC_RTD_CALIBRATING,
               SWEAC_RTD_RUNNING,SWEAC_RTD_FAILED } sweac_rtd_phase;
typedef struct {
    sweac_rtd_spi bus;
    sweac_rtd_conversion conversion;
    sweac_rtd_result last;
    sweac_rtd_phase phase;
    uint32_t started_ms, last_ready_ms, last_poll_ms;
    sweac_rtd_fault fault;
    uint8_t id;
    uint32_t offset;
    uint32_t conversion_count; /* increments only after a complete DATA read */
    bool saw_cal_busy; /* require RDY high before accepting calibration done */
} sweac_rtd;
/* Explicit startup performs chip reset/ID, verified register writes and
 * triggers internal ZERO calibration. No actuator or permission outputs. */
bool sweac_rtd_start(sweac_rtd *d,sweac_rtd_spi spi,uint32_t now_ms);
/* Once per >=10ms from main loop; never an ISR. One bounded register-read
 * sequence per poll; pending calibrations and conversions have deadlines. */
void sweac_rtd_poll(sweac_rtd *d,uint32_t now_ms);
sweac_rtd_result sweac_rtd_latest(const sweac_rtd *d,uint32_t now_ms);
#endif
