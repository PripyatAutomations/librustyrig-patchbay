/* SPDX-License-Identifier: MIT */
#ifndef RRPB_ABI_H
#define RRPB_ABI_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32)
# define RRPB_EXPORT __declspec(dllexport)
#else
# define RRPB_EXPORT __attribute__((visibility("default")))
#endif
/* Change this whenever the public C binary contract changes. */
#define RRPB_MODULE_ABI_VERSION 1u
#define RRPB_MODULE_ABI_FINGERPRINT "rrpb-abi-1:20261226"
/* ABI strings are build contracts, not source revision IDs. */
typedef struct rrpb_block_descriptor {
    const char *type_id;            /* persisted, stable across generations */
    const char *label;
    const char *category;
    uint32_t schema_version;       /* block state/pin schema */
} rrpb_block_descriptor;
typedef struct rrpb_host_api {
    uint32_t size;
    void (*log)(int level, const char *message);
} rrpb_host_api;
typedef struct rrpb_module_descriptor {
    uint32_t size;
    uint32_t abi_version;
    const char *abi_fingerprint;
    const char *module_id;          /* stable module identity */
    uint64_t generation;           /* numeric build generation, UTC YYYYMMDDNNNNNN */
    const char *source_revision;    /* diagnostic only */
    const rrpb_block_descriptor *blocks;
    size_t block_count;
    bool (*init)(const rrpb_host_api *host);
    bool (*can_unload)(void);
    void (*shutdown)(void);
} rrpb_module_descriptor;
/* Export this exact unmangled symbol from each module. */
typedef const rrpb_module_descriptor *(*rrpb_module_query_fn)(void);
RRPB_EXPORT const rrpb_module_descriptor *rrpb_module_query(void);
#endif
