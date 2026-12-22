// As bibliotecas do UIFlow2 que os projetos simples usam, refeitas sobre a janela:
// M5 (begin, update, Lcd/Display, Speaker, Widgets), hardware.MatrixKeyboard, utility e os.
#include <stdio.h>
#include <string.h>
#include "py/objmodule.h"
#include "py/mphal.h"
#include "py/objstr.h"
#include "py/runtime.h"
#include "camada.h"
#include "motor.h"

#define MODULO(nome) \
    static MP_DEFINE_CONST_DICT(nome##_dict, nome##_tab); \
    const mp_obj_module_t nome = {.base = {&mp_type_module}, .globals = (mp_obj_dict_t*)&nome##_dict}
#define F(nome, min, max) static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(nome##_o, min, max, nome)
#define M(q, f) {MP_ROM_QSTR(MP_QSTR_##q), MP_ROM_PTR(&f##_o)}
#define I(k) mp_obj_get_int(a[k])

// ---- Lcd / Display ----
static uint32_t g_ct = 0xFFFFFF, g_cf = 0;
static int g_fonte = 2;
static float g_tam = 1;
static mp_obj_t lcd_limpar(size_t n, const mp_obj_t* a) { cm_limpar(n ? I(0) : 0); return mp_const_none; }
F(lcd_limpar, 0, 1);
static mp_obj_t lcd_largura(void) { return MP_OBJ_NEW_SMALL_INT(JANELA_L); }
static MP_DEFINE_CONST_FUN_OBJ_0(lcd_largura_o, lcd_largura);
static mp_obj_t lcd_altura(void) { return MP_OBJ_NEW_SMALL_INT(JANELA_A); }
static MP_DEFINE_CONST_FUN_OBJ_0(lcd_altura_o, lcd_altura);
static mp_obj_t lcd_fillRect(size_t n, const mp_obj_t* a) { cm_ret(I(0), I(1), I(2), I(3), 0, I(4), true); return mp_const_none; }
F(lcd_fillRect, 5, 5);
static mp_obj_t lcd_drawRect(size_t n, const mp_obj_t* a) { cm_ret(I(0), I(1), I(2), I(3), 0, I(4), false); return mp_const_none; }
F(lcd_drawRect, 5, 5);
static mp_obj_t lcd_fillRoundRect(size_t n, const mp_obj_t* a) { cm_ret(I(0), I(1), I(2), I(3), I(4), I(5), true); return mp_const_none; }
F(lcd_fillRoundRect, 6, 6);
static mp_obj_t lcd_drawRoundRect(size_t n, const mp_obj_t* a) { cm_ret(I(0), I(1), I(2), I(3), I(4), I(5), false); return mp_const_none; }
F(lcd_drawRoundRect, 6, 6);
static mp_obj_t lcd_fillCircle(size_t n, const mp_obj_t* a) { cm_circulo(I(0), I(1), I(2), I(3), true); return mp_const_none; }
F(lcd_fillCircle, 4, 4);
static mp_obj_t lcd_drawCircle(size_t n, const mp_obj_t* a) { cm_circulo(I(0), I(1), I(2), I(3), false); return mp_const_none; }
F(lcd_drawCircle, 4, 4);
static mp_obj_t lcd_drawLine(size_t n, const mp_obj_t* a) { cm_linha(I(0), I(1), I(2), I(3), I(4)); return mp_const_none; }
F(lcd_drawLine, 5, 5);
static mp_obj_t lcd_drawPixel(size_t n, const mp_obj_t* a) { cm_ret(I(0), I(1), 1, 1, 0, I(2), true); return mp_const_none; }
F(lcd_drawPixel, 3, 3);
static mp_obj_t lcd_setCursor(size_t n, const mp_obj_t* a) { cm_cursor(I(0), I(1)); return mp_const_none; }
F(lcd_setCursor, 2, 2);
static mp_obj_t lcd_setTextColor(size_t n, const mp_obj_t* a) { g_ct = I(0); if (n > 1) g_cf = I(1); cm_cor_texto(g_ct, g_cf); return mp_const_none; }
F(lcd_setTextColor, 1, 2);
static mp_obj_t lcd_setTextSize(size_t n, const mp_obj_t* a) { g_tam = mp_obj_get_float(a[0]); cm_fonte(g_fonte, g_tam); return mp_const_none; }
F(lcd_setTextSize, 1, 1);
static mp_obj_t lcd_setFont(size_t n, const mp_obj_t* a) { g_fonte = I(0); cm_fonte(g_fonte, g_tam); return mp_const_none; }
F(lcd_setFont, 1, 1);
static mp_obj_t lcd_print(size_t n, const mp_obj_t* a) {
    if (n > 1) { g_ct = I(1); cm_cor_texto(g_ct, g_cf); }
    cm_print(mp_obj_str_get_str(mp_obj_is_str(a[0]) ? a[0] : mp_call_function_1(MP_OBJ_FROM_PTR(&mp_type_str), a[0])));
    return mp_const_none;
}
F(lcd_print, 1, 2);
static mp_obj_t lcd_drawString(size_t n, const mp_obj_t* a) { return MP_OBJ_NEW_SMALL_INT(cm_texto(g_fonte, g_tam, I(1), I(2), g_ct, g_cf, mp_obj_str_get_str(a[0]))); }
F(lcd_drawString, 3, 3);
static mp_obj_t nada(size_t n, const mp_obj_t* a) { return mp_const_none; }
F(nada, 0, 9);

static const mp_rom_map_elem_t lcd_tab[] = {
    M(fillScreen, lcd_limpar), M(clear, lcd_limpar), M(width, lcd_largura), M(height, lcd_altura),
    M(fillRect, lcd_fillRect), M(drawRect, lcd_drawRect), M(fillRoundRect, lcd_fillRoundRect),
    M(drawRoundRect, lcd_drawRoundRect), M(fillCircle, lcd_fillCircle), M(drawCircle, lcd_drawCircle),
    M(drawLine, lcd_drawLine), M(drawPixel, lcd_drawPixel), M(setCursor, lcd_setCursor),
    M(setTextColor, lcd_setTextColor), M(setTextSize, lcd_setTextSize), M(setFont, lcd_setFont),
    M(print, lcd_print), M(printf, lcd_print), M(drawString, lcd_drawString),
    M(setRotation, nada), M(setBrightness, nada), M(setTextScroll, nada),
};
MODULO(lcd);

// ---- Speaker ----
static mp_obj_t som_tom(size_t n, const mp_obj_t* a) { cm_tom(I(0), n > 1 ? I(1) : 200); return mp_const_none; }
F(som_tom, 1, 2);
static const mp_rom_map_elem_t som_tab[] = {
    M(tone, som_tom), M(begin, nada), M(end, nada), M(stop, nada), M(setVolume, nada), M(setVolumePercentage, nada),
};
MODULO(som);

// ---- Widgets ----
typedef struct { mp_obj_base_t base; int p[6]; uint32_t c, f; float tam; int fonte, larg; mp_obj_t texto; bool visivel; } wid_t;
extern const mp_obj_type_t w_label, w_title, w_rect, w_circ, w_line, w_tri;

static void w_desenhar(wid_t* w, bool apagar) {
    const uint32_t c = apagar ? cm_fundo() : w->c, f = apagar ? cm_fundo() : w->f;
    const int* p = w->p;
    if (w->base.type == &w_label) {
        if (apagar) cm_ret(p[0], p[1], w->larg, cm_altura(w->fonte, w->tam), 0, c, true);
        else w->larg = cm_texto(w->fonte, w->tam, p[0], p[1], c, f, mp_obj_str_get_str(w->texto));
    } else if (w->base.type == &w_title) {
        cm_ret(0, 0, JANELA_L, cm_altura(w->fonte, w->tam), 0, f, true);
        if (!apagar) cm_texto(w->fonte, w->tam, p[0], 0, c, f, mp_obj_str_get_str(w->texto));
    } else if (w->base.type == &w_rect) {
        cm_ret(p[0], p[1], p[2], p[3], 0, f, true); cm_ret(p[0], p[1], p[2], p[3], 0, c, false);
    } else if (w->base.type == &w_circ) {
        cm_circulo(p[0], p[1], p[2], f, true); cm_circulo(p[0], p[1], p[2], c, false);
    } else if (w->base.type == &w_line) {
        cm_linha(p[0], p[1], p[2], p[3], c);
    } else {
        cm_tri(p[0], p[1], p[2], p[3], p[4], p[5], f, true); cm_tri(p[0], p[1], p[2], p[3], p[4], p[5], c, false);
    }
}

// argumentos por posição ou por nome: i = inteiro em p[k], c/f = cores, s = tamanho, o = fonte, t = texto
typedef struct { uint16_t nome; char tipo; uint8_t k; } arg_t;
static void w_args(wid_t* w, const arg_t* d, int nd, size_t n, const mp_obj_t* a, mp_map_t* kw) {
    if ((int)n > nd) mp_raise_TypeError(MP_ERROR_TEXT("argumentos demais"));
    for (int i = 0; i < nd; i++) {
        mp_obj_t v = MP_OBJ_NULL;
        if (i < (int)n) v = a[i];
        else if (kw) { mp_map_elem_t* e = mp_map_lookup(kw, MP_OBJ_NEW_QSTR(d[i].nome), MP_MAP_LOOKUP); if (e) v = e->value; }
        if (v == MP_OBJ_NULL) continue;
        switch (d[i].tipo) {
            case 'i': w->p[d[i].k] = mp_obj_get_int(v); break;
            case 'c': w->c = mp_obj_get_int(v); break;
            case 'f': w->f = mp_obj_get_int(v); break;
            case 's': w->tam = mp_obj_get_float(v); break;
            case 'o': w->fonte = mp_obj_get_int(v); break;
            case 't': (void)mp_obj_str_get_str(v); w->texto = v; break;
        }
    }
}
#define Q(n) MP_QSTR_##n
static const arg_t A_label[] = {{Q(text),'t'},{Q(x),'i',0},{Q(y),'i',1},{Q(text_sz),'s'},{Q(text_c),'c'},{Q(bg_c),'f'},{Q(font),'o'}};
static const arg_t A_title[] = {{Q(text),'t'},{Q(text_x),'i',0},{Q(text_c),'c'},{Q(bg_c),'f'},{Q(font),'o'}};
static const arg_t A_rect[] = {{Q(x),'i',0},{Q(y),'i',1},{Q(w),'i',2},{Q(h),'i',3},{Q(color),'c'},{Q(fill_c),'f'}};
static const arg_t A_circ[] = {{Q(x),'i',0},{Q(y),'i',1},{Q(r),'i',2},{Q(color),'c'},{Q(fill_c),'f'}};
static const arg_t A_line[] = {{Q(x0),'i',0},{Q(y0),'i',1},{Q(x1),'i',2},{Q(y1),'i',3},{Q(color),'c'}};
static const arg_t A_tri[] = {{Q(x0),'i',0},{Q(y0),'i',1},{Q(x1),'i',2},{Q(y1),'i',3},{Q(x2),'i',4},{Q(y2),'i',5},{Q(color),'c'},{Q(fill_c),'f'}};
#define NA(x) (sizeof(x) / sizeof(x[0]))

static mp_obj_t w_novo(const mp_obj_type_t* t, size_t n, size_t nk, const mp_obj_t* a) {
    wid_t* w = mp_obj_malloc(wid_t, t);
    memset(w->p, 0, sizeof w->p);
    w->c = 0xFFFFFF; w->f = 0; w->tam = 1; w->fonte = 2; w->larg = 0; w->visivel = true;
    w->texto = MP_OBJ_NEW_QSTR(MP_QSTR_);
    mp_map_t kw;
    mp_map_init_fixed_table(&kw, nk, a + n);
    if (t == &w_label) w_args(w, A_label, NA(A_label), n, a, &kw);
    else if (t == &w_title) w_args(w, A_title, NA(A_title), n, a, &kw);
    else if (t == &w_rect) w_args(w, A_rect, NA(A_rect), n, a, &kw);
    else if (t == &w_circ) w_args(w, A_circ, NA(A_circ), n, a, &kw);
    else if (t == &w_line) w_args(w, A_line, NA(A_line), n, a, &kw);
    else w_args(w, A_tri, NA(A_tri), n, a, &kw);
    w_desenhar(w, false);
    return MP_OBJ_FROM_PTR(w);
}
// Mudar = apagar com a cor da tela, trocar o valor e desenhar de novo.
static mp_obj_t w_mudar(size_t n, const mp_obj_t* a, mp_map_t* kw, const arg_t* d, int nd) {
    wid_t* w = MP_OBJ_TO_PTR(a[0]);
    if (w->visivel) w_desenhar(w, true);
    w_args(w, d, nd, n - 1, a + 1, kw);
    if (w->visivel) w_desenhar(w, false);
    return mp_const_none;
}
#define MUDA(nome, ...) \
    static const arg_t nome##_a[] = {__VA_ARGS__}; \
    static mp_obj_t nome(size_t n, const mp_obj_t* a, mp_map_t* kw) { return w_mudar(n, a, kw, nome##_a, NA(nome##_a)); } \
    static MP_DEFINE_CONST_FUN_OBJ_KW(nome##_o, 1, nome)
MUDA(w_setText, {Q(text),'t'});
MUDA(w_setCursor, {Q(x),'i',0}, {Q(y),'i',1});
MUDA(w_setTextCursor, {Q(text_x),'i',0});
MUDA(w_setTextColor, {Q(text_c),'c'}, {Q(bg_c),'f'});
MUDA(w_setColor, {Q(color),'c'}, {Q(fill_c),'f'});
MUDA(w_setTextSize, {Q(text_sz),'s'});
MUDA(w_setFont, {Q(font),'o'});
MUDA(w_setRectSize, {Q(w),'i',2}, {Q(h),'i',3});
MUDA(w_setRadius, {Q(r),'i',2});
MUDA(w_setPoints, {Q(x0),'i',0},{Q(y0),'i',1},{Q(x1),'i',2},{Q(y1),'i',3},{Q(x2),'i',4},{Q(y2),'i',5});
static mp_obj_t w_setVisible(mp_obj_t s, mp_obj_t v) {
    wid_t* w = MP_OBJ_TO_PTR(s);
    w->visivel = mp_obj_is_true(v);
    w_desenhar(w, !w->visivel);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(w_setVisible_o, w_setVisible);

static const mp_rom_map_elem_t texto_tab[] = {
    M(setText, w_setText), M(setCursor, w_setCursor), M(setTextCursor, w_setTextCursor), M(setColor, w_setTextColor),
    M(setSize, w_setTextSize), M(setFont, w_setFont), M(setVisible, w_setVisible),
};
static MP_DEFINE_CONST_DICT(texto_d, texto_tab);
static const mp_rom_map_elem_t forma_tab[] = {
    M(setCursor, w_setCursor), M(setColor, w_setColor), M(setSize, w_setRectSize), M(setRadius, w_setRadius),
    M(setPoints, w_setPoints), M(setVisible, w_setVisible),
};
static MP_DEFINE_CONST_DICT(forma_d, forma_tab);
#define TIPO(t, q, d) MP_DEFINE_CONST_OBJ_TYPE(t, MP_QSTR_##q, MP_TYPE_FLAG_NONE, make_new, w_novo, locals_dict, &d)
TIPO(w_label, Label, texto_d);
TIPO(w_title, Title, texto_d);
TIPO(w_rect, Rectangle, forma_d);
TIPO(w_circ, Circle, forma_d);
TIPO(w_line, Line, forma_d);
TIPO(w_tri, Triangle, forma_d);

static const mp_rom_map_elem_t fontes_tab[] = {
    {MP_ROM_QSTR(MP_QSTR_ASCII7), MP_ROM_INT(0)}, {MP_ROM_QSTR(MP_QSTR_DejaVu9), MP_ROM_INT(1)},
    {MP_ROM_QSTR(MP_QSTR_DejaVu12), MP_ROM_INT(2)}, {MP_ROM_QSTR(MP_QSTR_DejaVu18), MP_ROM_INT(3)},
    {MP_ROM_QSTR(MP_QSTR_DejaVu24), MP_ROM_INT(4)}, {MP_ROM_QSTR(MP_QSTR_DejaVu40), MP_ROM_INT(5)},
};
MODULO(fontes);
#define P(q, o) {MP_ROM_QSTR(MP_QSTR_##q), MP_ROM_PTR(&o)}
static const mp_rom_map_elem_t widgets_tab[] = {
    M(fillScreen, lcd_limpar), M(setRotation, nada), M(setBrightness, nada), P(FONTS, fontes),
    P(Label, w_label), P(Title, w_title), P(Rectangle, w_rect), P(Circle, w_circ), P(Line, w_line), P(Triangle, w_tri),
};
MODULO(widgets);

// ---- teclado ----
MP_REGISTER_ROOT_POINTER(mp_obj_t m5_teclado_cb);
typedef struct { mp_obj_base_t base; } tec_t;
static int g_tecla;
extern const mp_obj_type_t tec_tipo;
static const tec_t tec_unico = {{&tec_tipo}};
static mp_obj_t tec_novo(const mp_obj_type_t* t, size_t n, size_t nk, const mp_obj_t* a) { return MP_OBJ_FROM_PTR(&tec_unico); }
static bool tec_tem(void) { if (!g_tecla) g_tecla = cm_tecla(); return g_tecla != 0; }
static mp_obj_t tec_get_key(mp_obj_t s) {
    if (!tec_tem()) return mp_const_none;
    const int t = g_tecla;
    g_tecla = 0;
    return MP_OBJ_NEW_SMALL_INT(t);
}
static MP_DEFINE_CONST_FUN_OBJ_1(tec_get_key_o, tec_get_key);
static mp_obj_t tec_get_string(mp_obj_t s) {
    mp_obj_t t = tec_get_key(s);
    if (t == mp_const_none) return t;
    const char ch = mp_obj_get_int(t);
    return mp_obj_new_str(&ch, 1);
}
static MP_DEFINE_CONST_FUN_OBJ_1(tec_get_string_o, tec_get_string);
static mp_obj_t tec_is_pressed(mp_obj_t s) { return mp_obj_new_bool(tec_tem()); }
static MP_DEFINE_CONST_FUN_OBJ_1(tec_is_pressed_o, tec_is_pressed);
static mp_obj_t tec_set_callback(mp_obj_t s, mp_obj_t f) { MP_STATE_PORT(m5_teclado_cb) = f; return mp_const_none; }
static MP_DEFINE_CONST_FUN_OBJ_2(tec_set_callback_o, tec_set_callback);
static mp_obj_t tec_tick(mp_obj_t s) {
    mp_obj_t f = MP_STATE_PORT(m5_teclado_cb);
    if (f != MP_OBJ_NULL && f != mp_const_none && tec_tem()) {
        mp_call_function_1(f, s);
        g_tecla = 0;
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(tec_tick_o, tec_tick);
static const mp_rom_map_elem_t tec_tab[] = {
    M(get_key, tec_get_key), M(get_string, tec_get_string), M(is_pressed, tec_is_pressed),
    M(set_callback, tec_set_callback), M(tick, tec_tick),
};
static MP_DEFINE_CONST_DICT(tec_d, tec_tab);
MP_DEFINE_CONST_OBJ_TYPE(tec_tipo, MP_QSTR_MatrixKeyboard, MP_TYPE_FLAG_NONE, make_new, tec_novo, locals_dict, &tec_d);

static const mp_rom_map_elem_t hardware_tab[] = {{MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_hardware)}, P(MatrixKeyboard, tec_tipo)};
MODULO(hardware);
MP_REGISTER_MODULE(MP_QSTR_hardware, hardware);

// ---- M5 ----
// O que sobrou do programa anterior não vale para o próximo.
void modm5_iniciar(void) {
    MP_STATE_PORT(m5_teclado_cb) = MP_OBJ_NULL;
    g_ct = 0xFFFFFF; g_cf = 0; g_fonte = 2; g_tam = 1; g_tecla = 0;
    cm_fonte(2, 1); cm_cursor(0, 0); cm_cor_texto(g_ct, g_cf);
}
static mp_obj_t m5_begin(size_t n, const mp_obj_t* a) {
    modm5_iniciar();
    cm_limpar(0);
    return mp_const_none;
}
F(m5_begin, 0, 1);
static mp_obj_t m5_update(void) {
    mp_hal_delay_ms(1);
    return tec_tick(MP_OBJ_FROM_PTR(&tec_unico));
}
static MP_DEFINE_CONST_FUN_OBJ_0(m5_update_o, m5_update);
static const mp_rom_map_elem_t m5_tab[] = {
    {MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_M5)},
    M(begin, m5_begin), M(update, m5_update), P(Lcd, lcd), P(Display, lcd), P(Speaker, som), P(Widgets, widgets),
};
MODULO(m5);
MP_REGISTER_MODULE(MP_QSTR_M5, m5);

// ---- utility e os (o código gerado importa os dois) ----
static mp_obj_t ut_erro(mp_obj_t e) {
    vstr_t v; mp_print_t p;
    vstr_init_print(&v, 64, &p);
    mp_obj_print_exception(&p, e);
    cm_erro(vstr_null_terminated_str(&v));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(ut_erro_o, ut_erro);
static const mp_rom_map_elem_t util_tab[] = {{MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_utility)}, M(print_error_msg, ut_erro)};
MODULO(util);
MP_REGISTER_MODULE(MP_QSTR_utility, util);
static const mp_rom_map_elem_t os_tab[] = {{MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_os)}};
static MP_DEFINE_CONST_DICT(os_dict, os_tab);
const mp_obj_module_t os_vazio = {.base = {&mp_type_module}, .globals = (mp_obj_dict_t*)&os_dict};
MP_REGISTER_MODULE(MP_QSTR_os, os_vazio);
