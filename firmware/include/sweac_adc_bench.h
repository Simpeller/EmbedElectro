#ifndef SWEAC_ADC_BENCH_H
#define SWEAC_ADC_BENCH_H
#include "sweac_cm4_link.h"
#include "sweac_rtd.h"

#define SWEAC_ADC_BENCH_RTD 1u
#define SWEAC_ADC_BENCH_HEALTH 0x81u
#define SWEAC_ADC_BENCH_UNQUALIFIED 0x0001u
/* 0x0002 means raw is a DATA code, not that it is a valid measurement. */
#define SWEAC_ADC_BENCH_HAS_CODE 0x0002u
typedef struct { uint32_t sent_conversion; } sweac_adc_bench;

/* One snapshot at each TX slot. If conversions outrun TX, report the latest
 * with its original boot-local ID (gaps expected). Health uses ID zero. */
sweac_cm4_acquisition sweac_adc_bench_snapshot(sweac_adc_bench *stream,
    const sweac_rtd *adc, uint32_t tick, uint64_t uptime);
#endif