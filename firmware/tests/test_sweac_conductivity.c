#include "sweac_conductivity.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static sweac_cond_calibration synthetic_record(void) {
    /* Synthetic coefficients are test inputs, NOT field provisioning. */
    sweac_cond_calibration c={.provisioned=true,.calibration_id=42u,
        .cell_k_per_cm=1.0,.offset_us_cm=0.0,.gain=1.0,.alpha_per_c=0.02};
    return c;
}
static sweac_cond_sample synthetic_sample(double in_phase_a) {
    sweac_cond_sample s={.voltage_cos_v=0.1,.current_cos_a=in_phase_a,
        .excitation_hz=1000.0,.sampled_ms=1000u,.acquisition_ok=true,
        .excitation_ok=true,.phase_coherent=true};
    return s;
}
static sweac_rtd_result synthetic_j29(double temp_c) {
    sweac_rtd_result t={.valid=true,.fault=SWEAC_RTD_OK,
        .celsius=temp_c,.sampled_ms=1000u};
    return t;
}
static sweac_cond_result evaluate(const sweac_cond_sample *s,
    const sweac_rtd_result *t,const sweac_cond_calibration *c) {
    return sweac_cond_evaluate(s,t,c,1050u);
}
static void expect_fault(sweac_cond_fault f,const sweac_cond_sample *s,
    const sweac_rtd_result *t,const sweac_cond_calibration *c) {
    sweac_cond_result r=evaluate(s,t,c);
    if (r.valid || r.fault!=f)
        fprintf(stderr,"expected fault %d, got %d valid=%d\n",
                (int)f,(int)r.fault,(int)r.valid);
    assert(!r.valid && r.fault==f);
    assert(r.calibration_id==0u && r.conductivity_us_cm==0.0 &&
        r.conductivity_25_us_cm==0.0);
}
int main(void) {
    sweac_cond_calibration c=synthetic_record();
    sweac_cond_sample s=synthetic_sample(50e-6); /* 500 uS/cm, K=1 cm^-1 */
    sweac_rtd_result t=synthetic_j29(25);
    sweac_cond_result r=evaluate(&s,&t,&c);
    assert(r.valid && r.fault==SWEAC_COND_OK && r.calibration_id==42u);
    assert(fabs(r.conductivity_us_cm-500.0)<1e-9 &&
           fabs(r.conductivity_25_us_cm-500.0)<1e-9);
    /* 0..100 C (including bounds), independently varied alpha and true RTD. */
    for (unsigned deg=0;deg<=100;deg++) {
        t.celsius=(double)deg;
        for (unsigned j=1;j<=3;j++) {
            c.alpha_per_c=0.01*(double)j;
            s.current_cos_a=50e-6*(1.0+c.alpha_per_c*(t.celsius-25.0));
            r=evaluate(&s,&t,&c);
            assert(r.valid && fabs(r.conductivity_25_us_cm-500.0)<1e-8);
        }
    }
    c=synthetic_record(); s=synthetic_sample(60e-6); t=synthetic_j29(25);
    c.offset_us_cm=100.0;c.gain=1.1;c.cell_k_per_cm=0.5;
    /* raw = 300, corrected = (300-100)*1.1 = 220 uS/cm */
    r=evaluate(&s,&t,&c);
    assert(r.valid && fabs(r.conductivity_us_cm-220.0)<1e-9);
    c=synthetic_record();s=synthetic_sample(50e-6);
    /* V and I rotated together: admittance unchanged. */
    s.voltage_cos_v=0.08;s.voltage_sin_v=0.06;
    s.current_cos_a=40e-6;s.current_sin_a=30e-6;
    r=evaluate(&s,&t,&c);
    assert(r.valid && fabs(r.conductivity_us_cm-500.0)<1e-9);
    s=synthetic_sample(50e-6);
    c.provisioned=false;expect_fault(SWEAC_COND_UNPROVISIONED,&s,&t,&c);
    c.provisioned=true;c.calibration_id=0;
    expect_fault(SWEAC_COND_UNPROVISIONED,&s,&t,&c);
    c=synthetic_record();c.alpha_per_c=0;
    expect_fault(SWEAC_COND_CONFIG_FAULT,&s,&t,&c);
    c=synthetic_record();c.cell_k_per_cm=NAN;
    expect_fault(SWEAC_COND_CONFIG_FAULT,&s,&t,&c);
    c=synthetic_record();
    expect_fault(SWEAC_COND_ACQUISITION_FAULT,NULL,&t,&c);
    s.acquisition_ok=false;expect_fault(SWEAC_COND_ACQUISITION_FAULT,&s,&t,&c);
    s.acquisition_ok=true;s.excitation_ok=false;
    expect_fault(SWEAC_COND_ACQUISITION_FAULT,&s,&t,&c);
    s.excitation_ok=true;s.saturated=true;
    expect_fault(SWEAC_COND_SATURATED,&s,&t,&c);
    s.saturated=false;s.sampled_ms=549;
    expect_fault(SWEAC_COND_STALE,&s,&t,&c);
    s.sampled_ms=1000;t.valid=false;
    expect_fault(SWEAC_COND_TEMP_FAULT,&s,&t,&c);
    t=synthetic_j29(25);t.fault=SWEAC_RTD_OPEN;
    expect_fault(SWEAC_COND_TEMP_FAULT,&s,&t,&c);
    t=synthetic_j29(25);t.celsius=NAN;
    expect_fault(SWEAC_COND_TEMP_FAULT,&s,&t,&c);
    t=synthetic_j29(-0.01);expect_fault(SWEAC_COND_TEMP_FAULT,&s,&t,&c);
    t=synthetic_j29(100.01);expect_fault(SWEAC_COND_TEMP_FAULT,&s,&t,&c);
    t=synthetic_j29(25);t.sampled_ms=549;
    expect_fault(SWEAC_COND_STALE,&s,&t,&c);
    t.sampled_ms=700; /* both fresh, 300 ms apart */
    expect_fault(SWEAC_COND_STALE,&s,&t,&c);
    t=synthetic_j29(25);s.phase_coherent=false;
    expect_fault(SWEAC_COND_INCOHERENT,&s,&t,&c);
    s.phase_coherent=true;s.excitation_hz=1011;
    expect_fault(SWEAC_COND_INCOHERENT,&s,&t,&c);
    s.excitation_hz=1000;s.current_cos_a=-50e-6;
    expect_fault(SWEAC_COND_INCOHERENT,&s,&t,&c);
    s.current_cos_a=50e-6;s.current_sin_a=6e-6;
    expect_fault(SWEAC_COND_INCOHERENT,&s,&t,&c);
    s.current_sin_a=0;s.current_cos_a=0;
    expect_fault(SWEAC_COND_OPEN,&s,&t,&c);
    s.current_cos_a=50e-6;s.voltage_cos_v=0;
    expect_fault(SWEAC_COND_SHORT,&s,&t,&c);
    s.current_cos_a=0; /* both absent: not falsely reported as open */
    expect_fault(SWEAC_COND_ACQUISITION_FAULT,&s,&t,&c);
    s=synthetic_sample(50e-6);s.voltage_cos_v=1.01;
    expect_fault(SWEAC_COND_OUT_OF_RANGE,&s,&t,&c);
    s=synthetic_sample(50e-6);s.current_cos_a=10e-3;
    expect_fault(SWEAC_COND_OUT_OF_RANGE,&s,&t,&c);
    s=synthetic_sample(50e-6);s.current_cos_a=INFINITY;
    expect_fault(SWEAC_COND_INCOHERENT,&s,&t,&c);
    s=synthetic_sample(50e-6);s.current_cos_a=0.9e-6;
    expect_fault(SWEAC_COND_OUT_OF_RANGE,&s,&t,&c);
    s=synthetic_sample(50e-6);c=synthetic_record();
    /* uint32 millisecond wrap is accepted only when both ages are fresh. */
    s.sampled_ms=UINT32_MAX-15u;t.sampled_ms=UINT32_MAX-10u;
    r=sweac_cond_evaluate(&s,&t,&c,25u);
    assert(r.valid);
    s.sampled_ms=1000;t.sampled_ms=1000;
    expect_fault(SWEAC_COND_TEMP_FAULT,&s,NULL,&c);
    puts("conductivity numerical/RTD profile tests passed");
    return 0;
}
