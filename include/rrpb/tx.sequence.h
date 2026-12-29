/* SPDX-License-Identifier: MIT */
#ifndef RRPB_TX_SEQUENCE_H
#define RRPB_TX_SEQUENCE_H
/* Host-neutral TX sequencing logic. The backend's independent physical
 * watchdog and final PTT arbiter remain mandatory: a stalled graph cannot
 * force a hardware dekey on its own. No saved state grants RF permission. */
#include <rrpb/abi.h>
#include <stdint.h>
#define RRPB_TX_SEQUENCE_ABI_VERSION 1u
#define RRPB_TX_SEQUENCE_TYPE "control:tx-sequencer"
typedef enum {
    RRPB_TX_IDLE=0, RRPB_TX_PREPARE=1, RRPB_TX_KEYED=2,
    RRPB_TX_RELEASE=3, RRPB_TX_FAULT=4
} rrpb_tx_sequence_phase;
typedef enum {
    RRPB_TX_NO_FAULT=0, RRPB_TX_INTERLOCK=1, RRPB_TX_PREP_TIMEOUT=2,
    RRPB_TX_WATCHDOG=3, RRPB_TX_RELEASE_TIMEOUT=4,
    RRPB_TX_CLOCK=5, RRPB_TX_LOST_FEEDBACK=6
} rrpb_tx_sequence_fault;
typedef struct {
    uint32_t size;
    uint32_t phase, fault, initialized;
    int64_t phase_since_ms, keyed_since_ms, last_ms;
} rrpb_tx_sequence_state_v1;
typedef struct {
    uint32_t size;
    uint32_t prekey_delay_ms;      /* minimum relay settle before TX */
    uint32_t release_delay_ms;     /* minimum relay hold after RF OFF */
    uint32_t prepare_timeout_ms;   /* maximum wait for READY */
    uint32_t release_timeout_ms;   /* maximum wait for verified RF OFF */
    uint32_t max_tx_ms;            /* mandatory bounded transmit watchdog */
} rrpb_tx_sequence_config_v1;
typedef struct {
    /* REQ, PERMIT, READY and RF_OFF are explicit validated input signals.
     * RF_OFF is positive confirmation of actual hardware OFF, never merely
     * an echo of a command being sent to the radio. */
    bool request_valid, request;
    bool permit_valid, permit;
    bool ready_valid, ready;
    bool rf_off_valid, rf_off;
    bool reset_fault; /* explicit acknowledgement; only while RF OFF */
} rrpb_tx_sequence_input_v1;
typedef struct {
    uint32_t phase, fault;
    bool prepare; /* energized antenna/PA preparation output */
    bool key;     /* REQUEST toward server arbiter, never direct hardware */
    bool tx_ready;
    bool faulted;
} rrpb_tx_sequence_output_v1;
typedef struct {
    uint32_t size, abi_version;
    const char *provider_id, *type_id;
    void (*defaults)(rrpb_tx_sequence_config_v1 *);
    bool (*configure)(const rrpb_tx_sequence_config_v1 *);
    bool (*property_set)(rrpb_tx_sequence_config_v1 *,
                         const char *name, uint32_t value);
    void (*reset)(rrpb_tx_sequence_state_v1 *);
    bool (*step)(rrpb_tx_sequence_state_v1 *,
                 const rrpb_tx_sequence_config_v1 *,
                 const rrpb_tx_sequence_input_v1 *,int64_t monotonic_ms,
                 rrpb_tx_sequence_output_v1 *);
} rrpb_tx_sequence_api_v1;
typedef const rrpb_tx_sequence_api_v1 *(*rrpb_tx_sequence_entry_v1_fn)(uint32_t);
RRPB_EXPORT const rrpb_tx_sequence_api_v1 *rrpb_tx_sequence_entry_v1(uint32_t);
#endif
