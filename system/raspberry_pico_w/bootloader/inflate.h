#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*ota_inflate_write_cb)(void* ctx, const uint8_t* data, size_t len);

// Streaming RFC 1950 (zlib) / RFC 1951 (DEFLATE) decompressor with 32 KiB window.
// Flushes output in 4096-byte chunks and a final partial chunk.
// Returns 0 on success, negative value on error.
int ota_zlib_inflate(
    const uint8_t* src,
    size_t src_len,
    uint32_t expected_out_len,
    ota_inflate_write_cb write_cb,
    void* write_ctx);

#ifdef __cplusplus
}
#endif
