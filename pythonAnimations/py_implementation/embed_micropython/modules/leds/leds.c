// Include required definitions first.
#include "py/obj.h"
#include "py/runtime.h"
#include "py/builtin.h"
#include "port/micropython_embed.h"
#include "YALC_VMHooks.h"

#include <stdio.h>

static const YALC_VMHooks* get_hooks(void) {
    return (const YALC_VMHooks*)mp_embed_get_user_data();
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
