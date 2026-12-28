#include "protocol.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/shacccg.h>
#include <shacccg_ext.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef REQUEST_PATH
#define REQUEST_PATH "ux0:data/vita3k-shacc/request.bin"
#endif
#ifndef RESPONSE_PATH
#define RESPONSE_PATH "ux0:data/vita3k-shacc/response.bin"
#endif
#define MAX_SOURCE_BYTES (1024u * 1024u)
#define MAX_STRING_BYTES 1024u
#define EXTENSION_NOT_REQUESTED 0x7fffffffu

unsigned int _newlib_heap_size_user = 128u * 1024u * 1024u;

#if SHACC_SERVICE_STACK_BYTES > 0
const SceSize sceUserMainThreadStackSize = SHACC_SERVICE_STACK_BYTES;
#endif

#if SHACC_SERVICE_PRIVATE_ARENA_BYTES > 0
// Match VitaSX2 ShaderCompiler::InitializePrivateArena's bounded ownership.
// Vita3K implements mspace via host dlmalloc: this is not firmware allocation
// timing or a byte-identical allocator layout. Its HAVE_MMAP/HAVE_MORECORE=0
// build and the startup over-capacity check prohibit growth outside the span.
#define ARENA_GUARD_BYTES 64u
#define ARENA_CAPACITY (SHACC_SERVICE_PRIVATE_ARENA_BYTES - 2u * ARENA_GUARD_BYTES)
static SceUID g_arena_uid = -1;
static unsigned char *g_arena_backing;
static SceClibMspace g_mspace;
static uint32_t g_allocations;
static uint32_t g_frees;
static uint32_t g_allocation_failures;
static uint32_t g_range_failures;
static uint32_t g_largest_request;

static int arena_guards_hold(void) {
    if (!g_arena_backing)
        return 0;
    for (unsigned int index = 0; index < ARENA_GUARD_BYTES; ++index) {
        if (g_arena_backing[index] != 0xa5 ||
            g_arena_backing[ARENA_GUARD_BYTES + ARENA_CAPACITY + index] != 0x5a)
            return 0;
    }
    return 1;
}

static int arena_contains(const void *pointer, uint32_t bytes) {
    const uintptr_t base = (uintptr_t)(g_arena_backing + ARENA_GUARD_BYTES);
    const uintptr_t address = (uintptr_t)pointer;
    return address >= base && address - base < ARENA_CAPACITY &&
        bytes <= ARENA_CAPACITY - (address - base);
}

static int initialize_allocator(void) {
    g_arena_uid = sceKernelAllocMemBlock("Shacc fixed private arena",
        SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, SHACC_SERVICE_PRIVATE_ARENA_BYTES, NULL);
    if (g_arena_uid < 0)
        return -1;
    if (sceKernelGetMemBlockBase(g_arena_uid, (void **)&g_arena_backing) < 0 ||
        !g_arena_backing)
        return -1;
    memset(g_arena_backing, 0xa5, ARENA_GUARD_BYTES);
    memset(g_arena_backing + ARENA_GUARD_BYTES + ARENA_CAPACITY, 0x5a, ARENA_GUARD_BYTES);
    g_mspace = sceClibMspaceCreate(g_arena_backing + ARENA_GUARD_BYTES, ARENA_CAPACITY);
    if (!g_mspace)
        return -1;
    // Refuse an emulator allocator which silently obtains extra host memory.
    if (sceClibMspaceMalloc(g_mspace, ARENA_CAPACITY + 1u) != NULL)
        return -1;
    void *small = sceClibMspaceMalloc(g_mspace, 64u);
    if (!small || !arena_contains(small, 64u) || ((uintptr_t)small & 15u))
        return -1;
    memset(small, 0x3c, 64u);
    sceClibMspaceFree(g_mspace, small);
    if (!arena_guards_hold())
        return -1;
    sceClibPrintf("Shacc allocator=private-mspace backing=%u capacity=%u guard=%u over_capacity_rejected=1 small_roundtrip=1\n",
        SHACC_SERVICE_PRIVATE_ARENA_BYTES, ARENA_CAPACITY, ARENA_GUARD_BYTES);
    return 0;
}

static void release_allocator(void) {
    if (g_mspace)
        sceClibMspaceDestroy(g_mspace);
    g_mspace = NULL;
    if (g_arena_uid >= 0)
        sceKernelFreeMemBlock(g_arena_uid);
    g_arena_uid = -1;
    g_arena_backing = NULL;
}
#else
static int initialize_allocator(void) { return 0; }
static void release_allocator(void) {}
#endif

static SceShaccCgSourceFile g_source;

static SceShaccCgSourceFile *open_source(
    const char *file_name,
    const SceShaccCgSourceLocation *included_from,
    const SceShaccCgCompileOptions *compile_options,
    const char **error_string) {
    (void)file_name;
    (void)included_from;
    (void)compile_options;
    (void)error_string;
    return &g_source;
}

static void release_source(
    const SceShaccCgSourceFile *file,
    const SceShaccCgCompileOptions *compile_options) {
    (void)file;
    (void)compile_options;
}

static void *shacc_allocate(unsigned int size) {
#if SHACC_SERVICE_PRIVATE_ARENA_BYTES > 0
    ++g_allocations;
    if (size > g_largest_request)
        g_largest_request = size;
    void *pointer = sceClibMspaceMalloc(g_mspace, size);
    if (!pointer) {
        ++g_allocation_failures;
        if (g_allocation_failures == 1u)
            sceClibPrintf("Shacc allocator-first-failure request=%u allocations=%u frees=%u guards_ok=%d\n",
                size, g_allocations, g_frees, arena_guards_hold());
    } else if (!arena_contains(pointer, size)) {
        ++g_range_failures;
        return NULL;
    }
    return pointer;
#else
    return malloc(size);
#endif
}

static void shacc_free(void *pointer) {
#if SHACC_SERVICE_PRIVATE_ARENA_BYTES > 0
    if (!pointer)
        return;
    if (!arena_contains(pointer, 0)) {
        ++g_range_failures;
        return;
    }
    ++g_frees;
    sceClibMspaceFree(g_mspace, pointer);
#else
    free(pointer);
#endif
}

static int read_exact(SceUID fd, void *destination, uint32_t size) {
    uint8_t *cursor = (uint8_t *)destination;
    uint32_t remaining = size;
    while (remaining != 0) {
        const SceSSize amount = sceIoRead(fd, cursor, remaining);
        if (amount <= 0)
            return -1;
        cursor += amount;
        remaining -= (uint32_t)amount;
    }
    return 0;
}

static int write_exact(SceUID fd, const void *source, uint32_t size) {
    const uint8_t *cursor = (const uint8_t *)source;
    uint32_t remaining = size;
    while (remaining != 0) {
        const SceSSize amount = sceIoWrite(fd, cursor, remaining);
        if (amount <= 0)
            return -1;
        cursor += amount;
        remaining -= (uint32_t)amount;
    }
    return 0;
}

static uint32_t bounded_string_length(const char *text, uint32_t capacity) {
    uint32_t size = 0;
    if (!text)
        return 0;
    while (size < capacity && text[size] != '\0')
        ++size;
    return size;
}

static int write_response(
    int status,
    int module_result,
    int extension_result,
    int allocator_result,
    const char *compiler_version,
    const SceShaccCgCompileOutput *output) {
    const uint32_t compiler_version_size =
        bounded_string_length(compiler_version, 255u);
    uint32_t diagnostic_count = 0;
    uint32_t program_size = 0;
    if (output) {
        if (output->diagnosticCount > 0 && output->diagnostics)
            diagnostic_count = (uint32_t)output->diagnosticCount;
        if (output->programSize != 0 && output->programData)
            program_size = output->programSize;
    }

    ShaccHostResponseHeader header;
    memset(&header, 0, sizeof(header));
    header.magic = SHACC_HOST_RESPONSE_MAGIC;
    header.version = SHACC_HOST_PROTOCOL_VERSION;
    header.header_size = sizeof(header);
    header.status = status;
    header.module_load_result = module_result;
    header.extension_result = extension_result;
    header.allocator_result = allocator_result;
    header.compiler_version_size = compiler_version_size;
    header.diagnostic_count = diagnostic_count;
    header.program_size = program_size;

    const SceUID fd = sceIoOpen(
        RESPONSE_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0)
        return SHACC_HOST_STATUS_RESPONSE_WRITE_FAILED;

    int write_failed = write_exact(fd, &header, sizeof(header));
    if (!write_failed && compiler_version_size != 0)
        write_failed = write_exact(fd, compiler_version, compiler_version_size);

    for (uint32_t index = 0; !write_failed && index < diagnostic_count; ++index) {
        const SceShaccCgDiagnosticMessage *diagnostic = &output->diagnostics[index];
        ShaccHostDiagnosticHeader diagnostic_header;
        memset(&diagnostic_header, 0, sizeof(diagnostic_header));
        diagnostic_header.level = (uint32_t)diagnostic->level;
        diagnostic_header.code = diagnostic->code;
        if (diagnostic->location) {
            diagnostic_header.line = diagnostic->location->lineNumber;
            diagnostic_header.column = diagnostic->location->columnNumber;
        }
        diagnostic_header.message_size =
            bounded_string_length(diagnostic->message, 64u * 1024u);
        write_failed = write_exact(fd, &diagnostic_header, sizeof(diagnostic_header));
        if (!write_failed && diagnostic_header.message_size != 0) {
            write_failed = write_exact(
                fd, diagnostic->message, diagnostic_header.message_size);
        }
    }

    if (!write_failed && program_size != 0)
        write_failed = write_exact(fd, output->programData, program_size);

    sceIoClose(fd);
    return write_failed ? SHACC_HOST_STATUS_RESPONSE_WRITE_FAILED : status;
}

static int load_compiler_module(void) {
    static const char *const candidates[] = {
        "ur0:data/external/libshacccg.suprx",
        "ur0:data/libshacccg.suprx",
        "ur0:/data/external/libshacccg.suprx",
        "ur0:/data/libshacccg.suprx",
    };
    int result = -1;
    for (uint32_t index = 0; index < sizeof(candidates) / sizeof(candidates[0]); ++index) {
        result = sceKernelLoadStartModule(candidates[index], 0, NULL, 0, NULL, NULL);
        if (result >= 0)
            break;
    }
    return result;
}

int main(void) {
    ShaccHostRequestHeader request;
    memset(&request, 0, sizeof(request));

    const SceUID request_fd = sceIoOpen(REQUEST_PATH, SCE_O_RDONLY, 0);
    if (request_fd < 0) {
        write_response(SHACC_HOST_STATUS_REQUEST_OPEN_FAILED, 0, 0, 0, NULL, NULL);
        return SHACC_HOST_STATUS_REQUEST_OPEN_FAILED;
    }
    if (read_exact(request_fd, &request, sizeof(request)) < 0 ||
        request.magic != SHACC_HOST_REQUEST_MAGIC ||
        request.version != SHACC_HOST_PROTOCOL_VERSION ||
        request.header_size != sizeof(request) ||
        request.profile > SCE_SHACCCG_PROFILE_FP ||
        request.optimization_level > 3u ||
        request.entry_size == 0 || request.entry_size > MAX_STRING_BYTES ||
        request.source_name_size == 0 || request.source_name_size > MAX_STRING_BYTES ||
        request.source_size == 0 || request.source_size > MAX_SOURCE_BYTES) {
        sceIoClose(request_fd);
        write_response(SHACC_HOST_STATUS_REQUEST_INVALID, 0, 0, 0, NULL, NULL);
        return SHACC_HOST_STATUS_REQUEST_INVALID;
    }

    char *entry = (char *)malloc(request.entry_size + 1u);
    char *source_name = (char *)malloc(request.source_name_size + 1u);
    char *source = (char *)malloc(request.source_size + 1u);
    if (!entry || !source_name || !source ||
        read_exact(request_fd, entry, request.entry_size) < 0 ||
        read_exact(request_fd, source_name, request.source_name_size) < 0 ||
        read_exact(request_fd, source, request.source_size) < 0) {
        sceIoClose(request_fd);
        free(entry);
        free(source_name);
        free(source);
        write_response(SHACC_HOST_STATUS_OUT_OF_MEMORY, 0, 0, 0, NULL, NULL);
        return SHACC_HOST_STATUS_OUT_OF_MEMORY;
    }
    sceIoClose(request_fd);
    entry[request.entry_size] = '\0';
    source_name[request.source_name_size] = '\0';
    source[request.source_size] = '\0';

    if (initialize_allocator() < 0) {
        write_response(SHACC_HOST_STATUS_OUT_OF_MEMORY, 0, 0, -1, NULL, NULL);
        release_allocator();
        free(entry);
        free(source_name);
        free(source);
        return SHACC_HOST_STATUS_OUT_OF_MEMORY;
    }

    const int module_result = load_compiler_module();
    if (module_result < 0) {
        write_response(
            SHACC_HOST_STATUS_MODULE_LOAD_FAILED, module_result, 0, 0, NULL, NULL);
        free(entry);
        free(source_name);
        free(source);
        release_allocator();
        return SHACC_HOST_STATUS_MODULE_LOAD_FAILED;
    }

    int extension_result = (int)EXTENSION_NOT_REQUESTED;
    if ((request.flags & SHACC_HOST_FLAG_EXTENSIONS) != 0) {
        extension_result = sceShaccCgExtEnableExtensions();
        if (extension_result < 0) {
            write_response(
                SHACC_HOST_STATUS_EXTENSION_INIT_FAILED,
                module_result,
                extension_result,
                0,
                NULL,
                NULL);
            free(entry);
            free(source_name);
            free(source);
            release_allocator();
            return SHACC_HOST_STATUS_EXTENSION_INIT_FAILED;
        }
    }

    const int allocator_result = sceShaccCgSetDefaultAllocator(shacc_allocate, shacc_free);
    if (allocator_result < 0) {
        write_response(
            SHACC_HOST_STATUS_COMPILER_INIT_FAILED,
            module_result,
            extension_result,
            allocator_result,
            NULL,
            NULL);
        if ((request.flags & SHACC_HOST_FLAG_EXTENSIONS) != 0)
            sceShaccCgExtDisableExtensions();
        free(entry);
        free(source_name);
        free(source);
        release_allocator();
        return SHACC_HOST_STATUS_COMPILER_INIT_FAILED;
    }

    g_source.fileName = source_name;
    g_source.text = source;
    g_source.size = request.source_size;

    SceShaccCgCallbackList callbacks;
    sceShaccCgInitializeCallbackList(&callbacks, SCE_SHACCCG_TRIVIAL);
    callbacks.openFile = open_source;
    callbacks.releaseFile = release_source;

    SceShaccCgCompileOptions options;
    const int options_result = sceShaccCgInitializeCompileOptions(&options);
    const char *compiler_version = sceShaccCgGetVersionString();
    int status = SHACC_HOST_STATUS_COMPILER_INIT_FAILED;
    const SceShaccCgCompileOutput *output = NULL;
    if (options_result >= 0) {
        options.mainSourceFile = source_name;
        options.targetProfile = (SceShaccCgTargetProfile)request.profile;
        options.entryFunctionName = entry;
        options.useFx = 1;
        options.locale = SCE_SHACCCG_ENGLISH;
        options.optimizationLevel = (SceInt32)request.optimization_level;
        options.useFastmath = (request.flags & SHACC_HOST_FLAG_FAST_MATH) != 0;
        options.useFastprecision =
            (request.flags & SHACC_HOST_FLAG_FAST_PRECISION) != 0;
        options.useFastint = (request.flags & SHACC_HOST_FLAG_FAST_INT) != 0;
        options.warningLevel = (SceInt32)request.warning_level;
        options.pedantic = (request.flags & SHACC_HOST_FLAG_PEDANTIC) != 0;
        options.performanceWarnings =
            (request.flags & SHACC_HOST_FLAG_PERFORMANCE_WARNINGS) != 0;
        output = sceShaccCgCompileProgram(&options, &callbacks, 0);
        status = output && output->programData && output->programSize != 0
            ? SHACC_HOST_STATUS_SUCCESS
            : SHACC_HOST_STATUS_COMPILE_FAILED;
    }

#if SHACC_SERVICE_PRIVATE_ARENA_BYTES > 0
    // The compiler can fail again during teardown after reporting an error.
    // Preserve the allocation evidence before destroying any returned output.
    sceClibPrintf("Shacc allocator-after-compile allocations=%u frees=%u failures=%u range_failures=%u largest_request=%u guards_ok=%d compiler_status=%d\n",
        g_allocations, g_frees, g_allocation_failures, g_range_failures,
        g_largest_request, arena_guards_hold(), status);
    if (!arena_guards_hold() || g_range_failures || g_allocation_failures)
        status = SHACC_HOST_STATUS_OUT_OF_MEMORY;
#endif
    int response_result = write_response(
        status,
        module_result,
        extension_result,
        allocator_result,
        compiler_version,
        output);
    if (output)
        sceShaccCgDestroyCompileOutput(output);
    sceShaccCgReleaseCompiler();
    if ((request.flags & SHACC_HOST_FLAG_EXTENSIONS) != 0)
        sceShaccCgExtDisableExtensions();
    sceKernelStopUnloadModule(module_result, 0, NULL, 0, NULL, NULL);

#if SHACC_SERVICE_PRIVATE_ARENA_BYTES > 0
    const int guards_ok = arena_guards_hold();
    sceClibPrintf("Shacc allocator-final allocations=%u frees=%u failures=%u range_failures=%u largest_request=%u guards_ok=%d\n",
        g_allocations, g_frees, g_allocation_failures, g_range_failures,
        g_largest_request, guards_ok);
    if (!guards_ok || g_range_failures)
        response_result = write_response(SHACC_HOST_STATUS_OUT_OF_MEMORY,
            module_result, extension_result, allocator_result, NULL, NULL);
#endif
    release_allocator();

    g_source.fileName = NULL;
    g_source.text = NULL;
    g_source.size = 0;
    free(entry);
    free(source_name);
    free(source);
    return response_result;
}
