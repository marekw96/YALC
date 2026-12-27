/* This file is part of the MicroPython project, http://micropython.org/
 * The MIT License (MIT)
 * Copyright (c) 2022-2023 Damien P. George
 */

// Include common MicroPython embed configuration.
#include <port/mpconfigport_common.h>

// Use the minimal starting configuration (disables all optional features).
#define MICROPY_CONFIG_ROM_LEVEL                (MICROPY_CONFIG_ROM_LEVEL_MINIMUM)

// MicroPython configuration.
#define MICROPY_ENABLE_COMPILER                 (1)
#define MICROPY_ENABLE_GC                       (1)
#define MICROPY_PY_GC                           (1)
#define MODULE_LEDS_ENABLED (1)
#define MICROPY_FLOAT_IMPL MICROPY_FLOAT_IMPL_FLOAT


// Tune the parser to use less RAM by default.
#define MICROPY_ALLOC_QSTR_CHUNK_INIT (64)
#define MICROPY_ALLOC_PARSE_RULE_INIT (8)
#define MICROPY_ALLOC_PARSE_RULE_INC  (8)
#define MICROPY_ALLOC_PARSE_RESULT_INIT (8)
#define MICROPY_ALLOC_PARSE_RESULT_INC (8)
#define MICROPY_ALLOC_PARSE_CHUNK_INIT (64)

// Disable just the sys and os built-in modules.
#define MICROPY_PY_SYS (0)
#define MICROPY_PY_OS (0)

// Add random
#define MICROPY_PY_RANDOM                       (1)
#define MICROPY_PY_OS_URANDOM                   (1)
#define MICROPY_PY_RANDOM_EXTRA_FUNCS           (1)

// Route platform print output through YALC VM hooks.
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void yalc_vm_print_strn(const char *str, size_t len);
#ifdef __cplusplus
}
#endif
#define MP_PLAT_PRINT_STRN(str, len) yalc_vm_print_strn(str, len)