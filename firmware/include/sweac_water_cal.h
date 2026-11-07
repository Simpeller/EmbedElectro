#ifndef SWEAC_WATER_CAL_H
#define SWEAC_WATER_CAL_H

#include "sweac_conductivity.h"
#include "sweac_rtd.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Canonical, packed BYTE record (not a C struct): little-endian integers and
 * IEEE-754 binary64 coefficients. Signature covers domain SWEAC-WATER-CAL-V1
 * (without NUL), then bytes [0,100). Ed25519 detached signature bytes at
 * [100,164). Production verify callback MUST use an immutable trusted public
 * key, not a CRC, checksum, unhashed comparison, or callback-provided key.
 *   [0,4)   ASCII "SWC1"; [4,6) schema=1; [6,8) length=164
 *   [8,12)  record generation (nonzero, monotonic anti-rollback)
 *   [12,20) board identity u64; [20,28) probe identity u64
 *   [28,32) calibration ID u32; [32,36) solution identity u32
 *   [36,44) RTD Rref ohm; [44,52) measured total lead ohm
 *   [52,60) RTD electronics offset ohm; [60,68) RTD electronics gain
 *   [68,76) conductivity cell K cm^-1
 *   [76,84) conductivity raw offset uS/cm
 *   [84,92) conductivity gain; [92,100) solution alpha degC^-1
 * Identifiers must refer to the exact board, wired J29 Pt1000 probe and
 * calibration solution. An application MUST acquire trusted expected board,
 * probe and solution identities; arbitrary caller IDs cannot establish fit.
 * A trusted monotonic floor in rollback-resistant storage is mandatory.
 * No credentials/keys are compiled here. No record means no valid samples. */
#define SWEAC_WATER_CAL_SCHEMA 1u
#define SWEAC_WATER_CAL_BODY_BYTES 100u
#define SWEAC_WATER_CAL_BYTES 164u
#define SWEAC_WATER_CAL_SIG_BYTES 64u
#define SWEAC_WATER_CAL_DOMAIN "SWEAC-WATER-CAL-V1"

typedef struct {
    void *ctx;
    bool (*read_record)(void *ctx, uint8_t out[SWEAC_WATER_CAL_BYTES]);
    /* Verify Ed25519 over domain||body using independently trusted public key.
     * Return false when key unavailable, signature invalid or backend faulted. */
    bool (*verify_signature)(void *ctx, const uint8_t *domain,size_t domain_len,
        const uint8_t *body,size_t body_len,
        const uint8_t signature[SWEAC_WATER_CAL_SIG_BYTES]);
    /* Both callbacks must access authenticated rollback-resistant generation
     * storage. A power loss after successful commit may reject an old record;
     * never advance floor unless the matching signed record is persisted. */
    bool (*read_generation_floor)(void *ctx,uint32_t *floor);
    bool (*commit_generation_floor)(void *ctx,uint32_t generation);
} sweac_water_cal_trust;

typedef struct {
    bool valid;
    uint32_t generation,calibration_id,solution_id;
    uint64_t board_id,probe_id;
    sweac_rtd_conversion rtd;
    sweac_cond_calibration conductivity;
} sweac_water_cal_view;

/* Returns false and zeroes *out on ANY failure. If generation exceeds the
 * trusted floor, commit it BEFORE returning a view. Zero-initialized, raw, and
 * CRC-only records are never qualified. The verifier's real key provenance,
 * record calibration evidence, caller identity provenance and platform secure
 * boot remain commissioning requirements outside this portable module. */
bool sweac_water_cal_load(sweac_water_cal_view *out,
    const sweac_water_cal_trust *trust,
    uint64_t expected_board_id,uint64_t expected_probe_id,
    uint32_t expected_solution_id);

/* Read-only copies. RTD calibrated remains false: only actual ADC internal
 * calibration can set it true. metrology_verified derives exclusively from
 * successful signed calibration load; never synthesize it on sensor failure. */
bool sweac_water_cal_get_rtd(const sweac_water_cal_view *view,
    sweac_rtd_conversion *out);
bool sweac_water_cal_get_conductivity(const sweac_water_cal_view *view,
    sweac_cond_calibration *out);

#endif
