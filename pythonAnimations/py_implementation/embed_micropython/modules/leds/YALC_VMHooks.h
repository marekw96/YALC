#pragma once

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
} YALC_VMHooks;

#ifdef __cplusplus
}
#endif
