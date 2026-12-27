#pragma once

#include <stddef.h>
#include "port/micropython_embed.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _YALC_VMHooks {
    void* engine;
    void (*set_pixel)(void* engine, int id, int r, int g, int b);
    int (*get_number_of_pixels)(void* engine);
    void (*set_module_name)(void* engine, const char* str);
    void (*register_color_parameter)(void* engine, const char* name, const char* defaultValue);
    void (*register_input)(void* engine, const char* name, int type);
    void* output_ctx;
    void (*on_stdout)(void* output_ctx, const char* str, size_t len);
    void (*on_error)(void* output_ctx, const char* str, size_t len);
} YALC_VMHooks;

void yalc_vm_print_strn(const char *str, size_t len);
int yalc_vm_exec_str_ctx(mp_embed_ctx_t *ctx, const char *src);

#ifdef __cplusplus
}
#endif
