// Include required definitions first.
#include "py/obj.h"
#include "py/runtime.h"
#include "py/builtin.h"
#include "py/compile.h"
#include "py/mphal.h"
#include "py/mpprint.h"
#include "port/micropython_embed.h"
#include "YALC_VMHooks.h"

#include <stdio.h>
#include <string.h>

static const YALC_VMHooks* get_hooks(void) {
    if (mp_embed_get_context() == NULL) {
        return NULL;
    }
    return (const YALC_VMHooks*)mp_embed_get_user_data();
}

void yalc_vm_print_strn(const char *str, size_t len) {
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->on_stdout != NULL) {
        hooks->on_stdout(hooks->output_ctx, str, len);
    } else {
        mp_hal_stdout_tx_strn_cooked(str, len);
    }
}

static void yalc_vm_error_print_strn(void *data, const char *str, size_t len) {
    const YALC_VMHooks* hooks = (const YALC_VMHooks*)data;
    if (hooks != NULL && hooks->on_error != NULL) {
        hooks->on_error(hooks->output_ctx, str, len);
    } else {
        mp_hal_stdout_tx_strn_cooked(str, len);
    }
}

// Executes Python source on ctx and routes uncaught exceptions to on_error.
int yalc_vm_exec_str_ctx(mp_embed_ctx_t *ctx, const char *src) {
    int had_error = 0;
    mp_embed_ctx_t *prev = mp_embed_get_context();
    mp_embed_set_context(ctx);
#if MICROPY_ENABLE_COMPILER
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_lexer_t *lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, src, strlen(src), 0);
        qstr source_name = lex->source_name;
        mp_parse_tree_t parse_tree = mp_parse(lex, MP_PARSE_FILE_INPUT);
        mp_obj_t module_fun = mp_compile(&parse_tree, source_name, true);
        mp_call_function_0(module_fun);
        nlr_pop();
    } else {
        had_error = 1;
        const mp_print_t err_print = { (void*)get_hooks(), yalc_vm_error_print_strn };
        mp_obj_print_exception(&err_print, (mp_obj_t)nlr.ret_val);
    }
#endif
    mp_embed_set_context(prev);
    return had_error;
}

// This is the function which will be called from Python as leds.set_pixel_id_r_g_b(id, r, g, b).
static mp_obj_t leds_set_pixel_id_r_g_b(size_t n_args, const mp_obj_t *args) {
    (void)n_args;
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->set_pixel != NULL) {
        int id = mp_obj_get_int(args[0]);
        int r = mp_obj_get_int(args[1]);
        int g = mp_obj_get_int(args[2]);
        int b = mp_obj_get_int(args[3]);
        hooks->set_pixel(hooks->engine, id, r, g, b);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(leds_set_pixel_id_r_g_b_obj, 4, 4, leds_set_pixel_id_r_g_b);


static mp_obj_t leds_get_number_of_pixels(void) {
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->get_number_of_pixels != NULL) {
        return mp_obj_new_int(hooks->get_number_of_pixels(hooks->engine));
    }
    return mp_obj_new_int(0);
}
static MP_DEFINE_CONST_FUN_OBJ_0(leds_get_number_of_pixels_obj, leds_get_number_of_pixels);

static mp_obj_t leds_set_module_name(mp_obj_t name) {
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->set_module_name != NULL) {
        const char* name_str = mp_obj_str_get_str(name);
        hooks->set_module_name(hooks->engine, name_str);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(leds_set_module_name_obj, leds_set_module_name);

static mp_obj_t leds_register_color_parameter(mp_obj_t name, mp_obj_t defaultValue) {
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->register_color_parameter != NULL) {
        const char* name_str = mp_obj_str_get_str(name);
        const char* defaultvalue_str = mp_obj_str_get_str(defaultValue);
        hooks->register_color_parameter(hooks->engine, name_str, defaultvalue_str);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(leds_register_color_parameter_obj, leds_register_color_parameter);

static mp_obj_t leds_register_input(mp_obj_t name, mp_obj_t type) {
    const YALC_VMHooks* hooks = get_hooks();
    if (hooks != NULL && hooks->register_input != NULL) {
        const char* name_str = mp_obj_str_get_str(name);
        int type_int = mp_obj_get_int(type);
        hooks->register_input(hooks->engine, name_str, type_int);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(leds_register_input_obj, leds_register_input);

static const mp_rom_map_elem_t leds_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_leds) },
    { MP_ROM_QSTR(MP_QSTR_set_pixel_id_r_g_b), MP_ROM_PTR(&leds_set_pixel_id_r_g_b_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_number_of_pixels), MP_ROM_PTR(&leds_get_number_of_pixels_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_module_name), MP_ROM_PTR(&leds_set_module_name_obj) },
    { MP_ROM_QSTR(MP_QSTR_register_color_parameter), MP_ROM_PTR(&leds_register_color_parameter_obj) },
    { MP_ROM_QSTR(MP_QSTR_register_input), MP_ROM_PTR(&leds_register_input_obj) },
};
static MP_DEFINE_CONST_DICT(leds_module_globals, leds_module_globals_table);

// Define module object.
const mp_obj_module_t leds_user_cmodule = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t*)&leds_module_globals,
};


// Register the module to make it available in Python.
MP_REGISTER_MODULE(MP_QSTR_leds, leds_user_cmodule);
