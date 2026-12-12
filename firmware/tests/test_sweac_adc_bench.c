#include "sweac_adc_bench.h"
#include <assert.h>

int main(void) {
    sweac_adc_bench stream={0};
    sweac_rtd adc={.phase=SWEAC_RTD_FAILED,.fault=SWEAC_RTD_ID_FAULT,.id=0xff};
    sweac_cm4_acquisition a=sweac_adc_bench_snapshot(&stream,&adc,1,1);
    assert(a.sensor_id==SWEAC_ADC_BENCH_HEALTH && !a.acquisition_id && !a.valid);
    assert(a.raw==(0xffu|(SWEAC_RTD_FAILED<<8)));
    assert(a.flags==(SWEAC_ADC_BENCH_UNQUALIFIED|(SWEAC_RTD_ID_FAULT<<8)));
    adc=(sweac_rtd){.phase=SWEAC_RTD_CALIBRATING,.id=0x17};
    a=sweac_adc_bench_snapshot(&stream,&adc,2,2);
    assert(a.sensor_id==SWEAC_ADC_BENCH_HEALTH && (a.flags>>8)==SWEAC_RTD_NOT_READY);
    adc.phase=SWEAC_RTD_RUNNING;
    adc.conversion_count=4;
    adc.last=(sweac_rtd_result){.code=0x123456,.sampled_ms=UINT32_MAX-5,
        .fault=SWEAC_RTD_UNQUALIFIED};
    uint64_t now=(UINT64_C(1)<<32)+2;
    a=sweac_adc_bench_snapshot(&stream,&adc,2,now);
    assert(a.sensor_id==SWEAC_ADC_BENCH_RTD && a.acquisition_id==4);
    assert(a.timestamp_ms==now-8 && a.raw==0x123456 && !a.valid);
    assert(a.flags==(3u|(SWEAC_RTD_UNQUALIFIED<<8)));
    a=sweac_adc_bench_snapshot(&stream,&adc,3,now+1);
    assert(a.sensor_id==SWEAC_ADC_BENCH_HEALTH && !(a.flags&SWEAC_ADC_BENCH_HAS_CODE));
    adc.conversion_count=5;
    a=sweac_adc_bench_snapshot(&stream,&adc,600,now+598);
    assert(!a.acquisition_id && (a.flags>>8)==SWEAC_RTD_STALE);
    adc.phase=SWEAC_RTD_FAILED;
    adc.fault=SWEAC_RTD_SPI_FAULT;
    a=sweac_adc_bench_snapshot(&stream,&adc,601,now+599);
    assert(!a.acquisition_id && (a.flags>>8)==SWEAC_RTD_SPI_FAULT && !a.valid);
    adc.fault=SWEAC_RTD_CAL_FAULT;
    a=sweac_adc_bench_snapshot(&stream,&adc,602,now+600);
    assert(a.sensor_id==SWEAC_ADC_BENCH_HEALTH && !a.acquisition_id && !a.valid);
    assert(a.flags==(SWEAC_ADC_BENCH_UNQUALIFIED|(SWEAC_RTD_CAL_FAULT<<8)));
    /* A real but invalid full-scale code is not equivalent to a timeout:
     * it carries an acquisition ID, raw bits and a fault, never validity. */
    adc.phase=SWEAC_RTD_RUNNING;
    adc.conversion_count=6;
    adc.last=(sweac_rtd_result){.code=0xffffffu,.sampled_ms=603,.fault=SWEAC_RTD_OPEN};
    a=sweac_adc_bench_snapshot(&stream,&adc,603,now+601);
    assert(a.sensor_id==SWEAC_ADC_BENCH_RTD && a.acquisition_id==6 && a.raw==0xffffffu);
    assert(a.flags==(3u|(SWEAC_RTD_OPEN<<8)) && !a.valid && !a.calibration_id);
}