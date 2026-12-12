#include "sweac_adc_bench.h"

sweac_cm4_acquisition sweac_adc_bench_snapshot(sweac_adc_bench *stream,
    const sweac_rtd *adc, uint32_t tick, uint64_t uptime) {
    sweac_cm4_acquisition out={.sensor_id=SWEAC_ADC_BENCH_HEALTH,
        .timestamp_ms=uptime,.raw=(uint32_t)adc->id|((uint32_t)adc->phase<<8),
        .flags=SWEAC_ADC_BENCH_UNQUALIFIED};
    sweac_rtd_fault fault=adc->fault;
    uint32_t age=tick-adc->last.sampled_ms;
    if (adc->phase==SWEAC_RTD_RUNNING && adc->conversion_count) {
        fault=age>SWEAC_RTD_SAMPLE_MAX_AGE_MS ? SWEAC_RTD_STALE : adc->last.fault;
        if (age<=SWEAC_RTD_SAMPLE_MAX_AGE_MS && age<=uptime &&
            adc->conversion_count!=stream->sent_conversion) {
            stream->sent_conversion=adc->conversion_count;
            out.sensor_id=SWEAC_ADC_BENCH_RTD;
            out.acquisition_id=adc->conversion_count;
            out.timestamp_ms=uptime-age;
            out.raw=adc->last.code;
            out.flags|=SWEAC_ADC_BENCH_HAS_CODE;
        }
    } else if (adc->phase!=SWEAC_RTD_FAILED) fault=SWEAC_RTD_NOT_READY;
    out.flags|=(uint16_t)((uint16_t)fault<<8);
    return out;
}