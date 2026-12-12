#include "sweac_rtd.h"
#include <math.h>
#include <string.h>

/* IEC 60751, 0..100 C Callendar-Van Dusen: R/R0=1+A*T+B*T^2. */
#define PT1000_A 0.0039083
#define PT1000_B (-0.0000005775)
#define RTD_CH0 0x09u
#define RTD_CONFIG0 0x19u
#define RTD_FILTER0 0x21u
#define RTD_OFFSET0 0x29u
#define RTD_ADC_CONTROL 0x01u
#define RTD_IO_CONTROL1 0x03u
#define RTD_ID 0x05u
#define RTD_ERROR 0x06u
#define RTD_ERROR_EN 0x07u
#define RTD_STATUS 0x00u
#define RTD_DATA 0x02u
/* Rev F Table 64/68/69/72/74-76, pages 79-92: no undocumented bits.
 * MODE[5:2]: 2 standby, 5 internal ZERO-scale calibration. Gain=1 is
 * factory full-scale calibrated; Rev F p83 explicitly forbids internal
 * full-scale calibration at gain=1. Offset read-back proves ZERO cal done.
 * CONFIG0=0x0180: unipolar, REF1, gain1, buffered REF+/- and unbuffered
 * AIN+/- (AIN10 is near AVSS). Both reference buffers have >100mV
 * headroom for the specified 0..100C RTD and 250uA excitation.
 * ERROR_EN enables calibration, conversion, saturation and ref detect;
 * no AIN undervoltage monitor at GND, nor overvoltage with unverified cable. */
#define RTD_STANDBY 0x0008u
#define RTD_CAL_ZERO 0x0014u
#define RTD_ERROR_ENABLE 0x070840u
#define RTD_CONFIG 0x0180u
#define RTD_FILTER 0x000060u /* sinc4, FS=96, low power ~25 SPS */
#define RTD_CHANNEL 0x812au /* enable channel 0, setup 0, AIN9+/AIN10- */
#define RTD_IOUT 0x000300u /* IOUT1 OFF, IOUT0=250uA on AIN0 */
#define RTD_STATUS_RDY 0x80u
#define RTD_STATUS_ERROR 0x40u
#define RTD_STATUS_POR 0x10u
#define RTD_RELEVANT_ERRORS 0x000fffffu /* includes LDO_CAP_ERR bit19 */

static sweac_rtd_result bad(sweac_rtd_fault fault,uint32_t code,uint32_t ms) {
    sweac_rtd_result r={0};
    r.fault=fault;r.code=code;r.sampled_ms=ms;
    return r;
}
bool sweac_rtd_fit_electronics(uint32_t low_code, double low_standard_ohm,
    uint32_t high_code, double high_standard_ohm, double measured_ref_ohm,
    double *electrical_gain, double *electrical_offset_ohm) {
    if (!electrical_gain || !electrical_offset_ohm ||
        low_code==0 || low_code>=0xffffffu ||
        high_code<=low_code || high_code>=0xffffffu ||
        !isfinite(low_standard_ohm) || !isfinite(high_standard_ohm) ||
        low_standard_ohm<900.0 || high_standard_ohm>1500.0 ||
        high_standard_ohm-low_standard_ohm<200.0 ||
        !isfinite(measured_ref_ohm) || measured_ref_ohm<1000.0 ||
        measured_ref_ohm>10000.0) return false;
    double raw_lo=measured_ref_ohm*(double)low_code/16777216.0;
    double raw_hi=measured_ref_ohm*(double)high_code/16777216.0;
    double g=(raw_hi-raw_lo)/(high_standard_ohm-low_standard_ohm);
    double o=raw_lo-g*low_standard_ohm;
    if (!isfinite(g) || g<0.5 || g>1.5 || !isfinite(o) || fabs(o)>500.0)
        return false;
    *electrical_gain=g;
    *electrical_offset_ohm=o;
    return true;
}
sweac_rtd_result sweac_rtd_decode(uint32_t code,uint8_t status,
    uint32_t error,uint32_t sampled_ms,uint32_t now_ms,
    sweac_rtd_conversion c) {
    sweac_rtd_result out=bad(SWEAC_RTD_CAL_FAULT,code,sampled_ms);
    if (!c.calibrated) return out;
    out.fault=SWEAC_RTD_STALE;
    if ((uint32_t)(now_ms-sampled_ms)>SWEAC_RTD_SAMPLE_MAX_AGE_MS) return out;
    out.fault=SWEAC_RTD_ADC_FAULT;
    if (status&(RTD_STATUS_RDY|RTD_STATUS_ERROR|RTD_STATUS_POR) ||
        (status&15u)!=0 || error) return out;
    out.fault=SWEAC_RTD_CONFIG_FAULT;
    if (!isfinite(c.ref_ohm) || c.ref_ohm<1000 || c.ref_ohm>10000 ||
        !isfinite(c.lead_ohm) || c.lead_ohm<0 || c.lead_ohm>500 ||
        !isfinite(c.electrical_offset_ohm) || fabs(c.electrical_offset_ohm)>500 ||
        !isfinite(c.electrical_gain) || c.electrical_gain<0.5 || c.electrical_gain>1.5 ||
        !c.gain || c.gain>128 || (c.gain&(c.gain-1u))) return out;
    out.fault=SWEAC_RTD_INVALID_CODE;
    if (code==0 || code>0xffffffu) return out;
    out.fault=SWEAC_RTD_OPEN;
    if (code==0xffffffu) return out; /* saturated / open indistinguishable */
    double ratio=c.bipolar ? ((double)code-8388608.0)/8388608.0 :
                              (double)code/16777216.0;
    out.measured_ohm=c.ref_ohm*ratio/(double)c.gain;
    if (!isfinite(out.measured_ohm)) return bad(SWEAC_RTD_INVALID_CODE,code,sampled_ms);
    out.sensor_ohm=(out.measured_ohm-c.electrical_offset_ohm)/c.electrical_gain-
                    c.lead_ohm;
    out.fault=SWEAC_RTD_SHORT;
    if (out.sensor_ohm<100.0) return out;
    out.fault=SWEAC_RTD_OPEN;
    if (out.sensor_ohm>2000.0) return out;
    out.fault=SWEAC_RTD_OUT_OF_RANGE;
    if (out.sensor_ohm<999.95 || out.sensor_ohm>1385.11) return out;
    double ratio_sensor=out.sensor_ohm/1000.0;
    double discriminant=PT1000_A*PT1000_A-4.0*PT1000_B*(1.0-ratio_sensor);
    if (discriminant<0) return out;
    out.celsius=(-PT1000_A+sqrt(discriminant))/(2.0*PT1000_B);
    if (out.celsius<0 && out.celsius> -0.02) out.celsius=0;
    if (out.celsius>100 && out.celsius<100.02) out.celsius=100;
    if (out.celsius<0 || out.celsius>100 || !isfinite(out.celsius)) return out;
    if (!c.metrology_verified) {
        out.fault=SWEAC_RTD_UNQUALIFIED;
        return out; /* modeled values never become valid live sensor data */
    }
    out.valid=true;
    out.fault=SWEAC_RTD_OK;
    return out;
}
static bool exchange(sweac_rtd *d,const uint8_t *tx,uint8_t *rx,size_t n) {
    return d && d->bus.transfer && n && n<=9u &&
           d->bus.transfer(d->bus.ctx,tx,rx,n);
}
static bool rd(sweac_rtd *d,uint8_t addr,uint8_t size,uint32_t *v) {
    uint8_t tx[5]={0},rx[5]={0};
    if (!v || size<1 || size>3 || addr>0x3f) return false;
    tx[0]=(uint8_t)(0x40u|addr);
    if (!exchange(d,tx,rx,(size_t)(size+1u))) return false;
    *v=0;
    for (unsigned i=1;i<=size;i++) *v=(*v<<8)|rx[i];
    return true;
}
static bool wr(sweac_rtd *d,uint8_t addr,uint8_t size,uint32_t v) {
    uint8_t tx[4]={0},rx[4]={0};
    if (size<1 || size>3 || addr>0x3f) return false;
    tx[0]=addr;
    for (unsigned i=0;i<size;i++) tx[size-i]=(uint8_t)(v>>(8u*i));
    return exchange(d,tx,rx,(size_t)(size+1u));
}
static bool checked_write(sweac_rtd *d,uint8_t addr,uint8_t size,uint32_t v) {
    uint32_t back=0;
    return wr(d,addr,size,v) && rd(d,addr,size,&back) && back==v;
}
static void fail(sweac_rtd *d,sweac_rtd_fault reason) {
    if (!d) return;
    d->phase=SWEAC_RTD_FAILED;
    d->fault=reason;
    d->last.valid=false;
    d->last.fault=reason;
    /* Best effort: remove excitation and idle ADC. Hardware watchdog also
     * resets this diagnostic-only image; never enable actuator outputs. */
    (void)wr(d,RTD_IO_CONTROL1,3,0);
    (void)wr(d,RTD_ADC_CONTROL,2,RTD_STANDBY);
}
bool sweac_rtd_start(sweac_rtd *d,sweac_rtd_spi spi,uint32_t ms) {
    if (!d) return false;
    memset(d,0,sizeof(*d));
    d->fault=SWEAC_RTD_NOT_READY;
    d->last=bad(SWEAC_RTD_NOT_READY,0,ms);
    d->bus=spi;
    d->conversion=(sweac_rtd_conversion){
        .ref_ohm=SWEAC_RTD_REF_OHM,.lead_ohm=0,.electrical_offset_ohm=0,
        .electrical_gain=1,.gain=1u,.bipolar=false,.calibrated=false,
        .metrology_verified=false};
    if (!spi.transfer) {fail(d,SWEAC_RTD_SPI_FAULT);return false;}
    /* Rev F p80: >=64 consecutive DIN=1 clocks reset all device registers. */
    uint8_t reset[8],rx[8];
    memset(reset,0xff,sizeof(reset));
    if (!exchange(d,reset,rx,sizeof(reset))) {
        fail(d,SWEAC_RTD_SPI_FAULT);return false;
    }
    uint32_t id=0,status=0,errors=0;
    if (!rd(d,RTD_ID,1,&id) || !rd(d,RTD_STATUS,1,&status) ||
        !rd(d,RTD_ERROR,3,&errors)) {
        fail(d,SWEAC_RTD_SPI_FAULT);return false;
    }
    d->id=(uint8_t)id;
    /* Rev F p86 ID reset=0x17; upper nibble identifies AD7124-8;
     * lower nibble is manufacturer silicon revision, not a fixed ABI. */
    if ((id&0xf0u)!=0x10u) {fail(d,SWEAC_RTD_ID_FAULT);return false;}
    if (errors&~0x40u) {fail(d,SWEAC_RTD_ADC_FAULT);return false;}
    if (!checked_write(d,RTD_ADC_CONTROL,2,RTD_STANDBY) ||
        !checked_write(d,RTD_CH0,2,0u) ||
        !checked_write(d,RTD_CONFIG0,2,RTD_CONFIG) ||
        !checked_write(d,RTD_FILTER0,3,RTD_FILTER) ||
        !checked_write(d,RTD_ERROR_EN,3,RTD_ERROR_ENABLE) ||
        !checked_write(d,RTD_IO_CONTROL1,3,RTD_IOUT) ||
        !checked_write(d,RTD_CH0,2,RTD_CHANNEL) ||
        !checked_write(d,RTD_ADC_CONTROL,2,RTD_CAL_ZERO)) {
        fail(d,SWEAC_RTD_CONFIG_FAULT);return false;
    }
    d->phase=SWEAC_RTD_CALIBRATING;
    d->started_ms=ms;
    d->last_ready_ms=ms;
    d->last_poll_ms=ms-10u;
    return true;
}
void sweac_rtd_poll(sweac_rtd *d,uint32_t ms) {
    if (!d || (d->phase!=SWEAC_RTD_CALIBRATING && d->phase!=SWEAC_RTD_RUNNING)) return;
    uint32_t elapsed=(uint32_t)(ms-d->started_ms);
    if (d->phase==SWEAC_RTD_CALIBRATING && elapsed>SWEAC_RTD_CAL_TIMEOUT_MS) {
        fail(d,SWEAC_RTD_CAL_FAULT);return;
    }
    if (d->phase==SWEAC_RTD_RUNNING &&
        (uint32_t)(ms-d->last_ready_ms)>SWEAC_RTD_READY_TIMEOUT_MS) {
        fail(d,SWEAC_RTD_STALE);return;
    }
    if ((uint32_t)(ms-d->last_poll_ms)<10u) return;
    d->last_poll_ms=ms;
    uint32_t status=0,error=0;
    if (!rd(d,RTD_STATUS,1,&status)) {fail(d,SWEAC_RTD_SPI_FAULT);return;}
    if (status&RTD_STATUS_POR) {fail(d,SWEAC_RTD_ADC_FAULT);return;}
    if (!rd(d,RTD_ERROR,3,&error)) {fail(d,SWEAC_RTD_SPI_FAULT);return;}
    if ((status&RTD_STATUS_ERROR) || (error&RTD_RELEVANT_ERRORS)) {
        fail(d,d->phase==SWEAC_RTD_CALIBRATING ? SWEAC_RTD_CAL_FAULT : SWEAC_RTD_ADC_FAULT);
        return;
    }
    if (status&RTD_STATUS_RDY) {
        if (d->phase==SWEAC_RTD_CALIBRATING) d->saw_cal_busy=true;
        return;
    }
    if (d->phase==SWEAC_RTD_CALIBRATING) {
        if (!d->saw_cal_busy) {fail(d,SWEAC_RTD_CAL_FAULT);return;}
        if (!rd(d,RTD_OFFSET0,3,&d->offset)) {fail(d,SWEAC_RTD_SPI_FAULT);return;}
        if (d->offset==0 || d->offset==0xffffffu ||
            !checked_write(d,RTD_ADC_CONTROL,2,0u)) {
            fail(d,SWEAC_RTD_CAL_FAULT);return;
        }
        d->conversion.calibrated=true;
        d->phase=SWEAC_RTD_RUNNING;
        d->last_ready_ms=ms;
        return;
    }
    if ((status&15u)!=0u) {fail(d,SWEAC_RTD_ADC_FAULT);return;}
    uint32_t code=0;
    if (!rd(d,RTD_DATA,3,&code)) {fail(d,SWEAC_RTD_SPI_FAULT);return;}
    d->last=sweac_rtd_decode(code,(uint8_t)status,error,ms,ms,d->conversion);
    ++d->conversion_count;
    d->last_ready_ms=ms;
    /* An RTD disconnection or hard short invalidates this sample without
     * disabling ADC polling, so recovery is possible after reconnecting. */
}
sweac_rtd_result sweac_rtd_latest(const sweac_rtd *d,uint32_t ms) {
    if (!d) return bad(SWEAC_RTD_NOT_READY,0,ms);
    if (d->phase==SWEAC_RTD_FAILED) return bad(d->fault,d->last.code,d->last.sampled_ms);
    if (d->phase!=SWEAC_RTD_RUNNING || !d->last.valid) return d->last;
    if ((uint32_t)(ms-d->last.sampled_ms)>SWEAC_RTD_SAMPLE_MAX_AGE_MS)
        return bad(SWEAC_RTD_STALE,d->last.code,d->last.sampled_ms);
    return d->last;
}
