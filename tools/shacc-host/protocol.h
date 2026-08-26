// Vita3K Shacc host protocol. Kept C-compatible because the guest service is C.
#pragma once

#include <stdint.h>

#define SHACC_HOST_REQUEST_MAGIC 0x51434853u /* SHCQ */
#define SHACC_HOST_RESPONSE_MAGIC 0x52434853u /* SHCR */
#define SHACC_HOST_PROTOCOL_VERSION 1u

#define SHACC_HOST_FLAG_FAST_MATH (1u << 0)
#define SHACC_HOST_FLAG_FAST_PRECISION (1u << 1)
#define SHACC_HOST_FLAG_FAST_INT (1u << 2)
#define SHACC_HOST_FLAG_PEDANTIC (1u << 3)
#define SHACC_HOST_FLAG_PERFORMANCE_WARNINGS (1u << 4)
#define SHACC_HOST_FLAG_EXTENSIONS (1u << 5)

enum ShaccHostStatus {
    SHACC_HOST_STATUS_SUCCESS = 0,
    SHACC_HOST_STATUS_COMPILE_FAILED = 1,
    SHACC_HOST_STATUS_REQUEST_OPEN_FAILED = -1,
    SHACC_HOST_STATUS_REQUEST_INVALID = -2,
    SHACC_HOST_STATUS_OUT_OF_MEMORY = -3,
    SHACC_HOST_STATUS_MODULE_LOAD_FAILED = -4,
    SHACC_HOST_STATUS_EXTENSION_INIT_FAILED = -5,
    SHACC_HOST_STATUS_COMPILER_INIT_FAILED = -6,
    SHACC_HOST_STATUS_RESPONSE_WRITE_FAILED = -7,
};

typedef struct ShaccHostRequestHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    uint32_t profile;
    uint32_t optimization_level;
    uint32_t flags;
    uint32_t warning_level;
    uint32_t entry_size;
    uint32_t source_name_size;
    uint32_t source_size;
} ShaccHostRequestHeader;

typedef struct ShaccHostResponseHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t header_size;
    int32_t status;
    int32_t module_load_result;
    int32_t extension_result;
    int32_t allocator_result;
    uint32_t compiler_version_size;
    uint32_t diagnostic_count;
    uint32_t program_size;
} ShaccHostResponseHeader;

typedef struct ShaccHostDiagnosticHeader {
    uint32_t level;
    uint32_t code;
    uint32_t line;
    uint32_t column;
    uint32_t message_size;
} ShaccHostDiagnosticHeader;
