#include "amiibo_detail_view.h"
#include "amiibo_helper.h"
#include "db_header.h"
#include "i18n/language.h"
#include "mui_element.h"
#include "allmiibo_a_icon.h"
#include "settings.h"

#define ICON_LEFT 0xe1ac
#define ICON_RIGHT 0xe1aa
#define ICON_INFO 0xe0ae
#define ICON_BACK_LEFT 0xe069  // voltar (seta para a esquerda), como no menu
#define ICON_BACK_RIGHT 0xe068 // voltar (seta para a direita), como no menu

static void amiibo_detail_view_name_anim_exec(void *p, int32_t value) {
    amiibo_detail_view_t *p_amiibo_detail_view = p;
    p_amiibo_detail_view->name_offset = value;
}

static void amiibo_detail_view_draw_line(mui_canvas_t *p_canvas, int16_t offset, const char *text, uint16_t tw,
                                         uint8_t y) {
    uint8_t w = mui_canvas_get_width(p_canvas);
    if (tw > w - 4) {
        int16_t min_offset = -(int16_t)(tw - w + 8);
        mui_canvas_draw_utf8_clip(p_canvas, 4 + (offset < min_offset ? min_offset : offset), y, text);
    } else {
        mui_canvas_draw_utf8(p_canvas, (w - tw) / 2, y, text);
    }
}

static void amiibo_detail_view_on_draw(mui_view_t *p_view, mui_canvas_t *p_canvas) {
    char buff[64];
    amiibo_detail_view_t *p_amiibo_detail_view = p_view->user_data;
    ntag_t *ntag = p_amiibo_detail_view->ntag;
    uint8_t w = mui_canvas_get_width(p_canvas);

    // topo: posicao na pasta ("1/8"), centralizada
    mui_canvas_set_font(p_canvas, u8g2_font_wqy12_t_gb2312a);
    sprintf(buff, "%d/%d", p_amiibo_detail_view->focus + 1, p_amiibo_detail_view->max_ntags);
    mui_canvas_draw_utf8(p_canvas, (w - mui_canvas_get_utf8_width(p_canvas, buff)) / 2, 10, buff);

    // "!" no canto quando o amiibo NAO esta como somente leitura (jogos podem gravar nele)
    mui_canvas_set_font(p_canvas, u8g2_font_siji_t_6x10);
    if (!ntag->read_only) {
        mui_canvas_draw_glyph(p_canvas, 2, 10, ICON_INFO);
    }

    // modo "arquivo" ([File]): pasta imediata logo abaixo do X/X; arquivo sem extensao embaixo
    // modo "banco" ([DB]): uma linha com o nome do banco (ou do arquivo, se nao estiver no banco)
    const char *folder = NULL;
    uint8_t file_mode = settings_get_data()->amiibo_name_file;
    uint32_t head = to_little_endian_int32(&ntag->data[84]);
    uint32_t tail = to_little_endian_int32(&ntag->data[88]);
    const db_amiibo_t *amd = file_mode ? NULL : get_amiibo_by_id(head, tail);
    if (amd != NULL) {
        // chines simplificado (0) ou tradicional (2): usa o nome em chines se houver
        const char *name = (getLanguage() | LANGUAGE_ZH_TW) == LANGUAGE_ZH_TW && amd->name_cn[0]
                               ? amd->name_cn
                               : amd->name_en;
        snprintf(buff, sizeof(buff), "%s", name);
    } else {
        snprintf(buff, sizeof(buff), "%s", string_get_cstr(p_amiibo_detail_view->file_name));
        char *dot = strrchr(buff, '.');
        if (dot != NULL && dot != buff) {
            *dot = 0;
        }
    }
    if (file_mode && p_amiibo_detail_view->folder != NULL) {
        // so o ultimo nome do caminho ("/a/b" -> "b"); na raiz fica "/"
        folder = p_amiibo_detail_view->folder;
        const char *slash = strrchr(folder, '/');
        if (slash != NULL && slash[1] != 0) {
            folder = slash + 1;
        }
    }

    // meio: icone Allmiibo centralizado entre o X/X e o texto de baixo (pasta no modo [File]);
    // setas sempre no centro vertical da tela
    const uint8_t icon_y = folder ? 14 : 19;
    mui_canvas_set_font(p_canvas, u8g2_font_siji_t_6x10);
    mui_canvas_draw_xbm(p_canvas, (w - ALLMIIBO_A_ICON_W) / 2, icon_y, ALLMIIBO_A_ICON_W, ALLMIIBO_A_ICON_H,
                        allmiibo_a_icon_bits);
    const uint8_t arrow_y = 36; // setas no centro vertical da tela
    // esquerda: seta se houver anterior; senao, "voltar para a lista"
    mui_canvas_draw_glyph(p_canvas, 2, arrow_y, p_amiibo_detail_view->focus > 0 ? ICON_LEFT : ICON_BACK_LEFT);
    // direita: seta se houver proximo; no ultimo, "voltar" para o outro lado (com um so, nada)
    // (o glifo de voltar tem 12 px de avanco: fica a 2 px da borda)
    if (p_amiibo_detail_view->focus < p_amiibo_detail_view->max_ntags - 1) {
        mui_canvas_draw_glyph(p_canvas, w - 10, arrow_y, ICON_RIGHT);
    } else if (p_amiibo_detail_view->max_ntags > 1) {
        mui_canvas_draw_glyph(p_canvas, w - 14, arrow_y, ICON_BACK_RIGHT);
    }

    // textos: quem nao couber rola (as duas linhas usam a mesma animacao)
    mui_canvas_set_font(p_canvas, u8g2_font_wqy12_t_gb2312a);
    uint16_t tw = mui_canvas_get_utf8_width(p_canvas, buff);
    uint16_t fw = folder ? mui_canvas_get_utf8_width(p_canvas, folder) : 0;
    uint16_t maxw = tw > fw ? tw : fw;
    if ((uint16_t)(tw + fw) != p_amiibo_detail_view->name_width) {
        p_amiibo_detail_view->name_width = tw + fw;
        p_amiibo_detail_view->name_offset = 0;
        if (maxw > w - 4) {
            int32_t overflow = maxw - w + 8;
            mui_anim_set_time(&p_amiibo_detail_view->name_anim, MUI_TEXT_SCROLL_TIME(overflow * 100));
            mui_anim_set_values(&p_amiibo_detail_view->name_anim, 0, -overflow);
            mui_anim_set_auto_restart(&p_amiibo_detail_view->name_anim, true);
            mui_anim_start(&p_amiibo_detail_view->name_anim);
        } else {
            mui_anim_stop(&p_amiibo_detail_view->name_anim);
        }
    }
    amiibo_detail_view_draw_line(p_canvas, p_amiibo_detail_view->name_offset, buff, tw, 62);
    if (folder) {
        amiibo_detail_view_draw_line(p_canvas, p_amiibo_detail_view->name_offset, folder, fw, 49);
    }
}

static void amiibo_detail_view_on_input(mui_view_t *p_view, mui_input_event_t *event) {
    amiibo_detail_view_t *p_amiibo_detail_view = p_view->user_data;
    if (event->type == INPUT_TYPE_SHORT || event->type == INPUT_TYPE_REPEAT || event->type == INPUT_TYPE_LONG) {
        switch (event->key) {
        case INPUT_KEY_LEFT:
            if (p_amiibo_detail_view->focus > 0) {
                p_amiibo_detail_view->focus--;
            } else {
                // no primeiro arquivo: toque curto volta para a lista; segurar nao faz nada
                if (event->type == INPUT_TYPE_SHORT && p_amiibo_detail_view->event_cb) {
                    p_amiibo_detail_view->event_cb(AMIIBO_DETAIL_VIEW_EVENT_BACK_LIST, p_amiibo_detail_view);
                }
                break;
            }

            if (p_amiibo_detail_view->event_cb) {
                p_amiibo_detail_view->event_cb(AMIIBO_DETAIL_VIEW_EVENT_UPDATE, p_amiibo_detail_view);
            }
            break;
        case INPUT_KEY_RIGHT:
            if (p_amiibo_detail_view->focus < p_amiibo_detail_view->max_ntags - 1) {
                p_amiibo_detail_view->focus++;
            } else {
                // no ultimo arquivo: toque curto volta para a lista; segurar nao faz nada
                if (event->type == INPUT_TYPE_SHORT && p_amiibo_detail_view->event_cb) {
                    p_amiibo_detail_view->event_cb(AMIIBO_DETAIL_VIEW_EVENT_BACK_LIST, p_amiibo_detail_view);
                }
                break;
            }

            if (p_amiibo_detail_view->event_cb) {
                p_amiibo_detail_view->event_cb(AMIIBO_DETAIL_VIEW_EVENT_UPDATE, p_amiibo_detail_view);
            }
            break;
        case INPUT_KEY_CENTER:

            if (p_amiibo_detail_view->event_cb) {
                p_amiibo_detail_view->event_cb(AMIIBO_DETAIL_VIEW_EVENT_MENU, p_amiibo_detail_view);
            }
            break;
        }
    }
}

static void amiibo_detail_view_on_enter(mui_view_t *p_view) {
    amiibo_detail_view_t *p_amiibo_detail_view = p_view->user_data;
    p_amiibo_detail_view->name_width = 0; // reconfigura a rolagem no proximo desenho
}

static void amiibo_detail_view_on_exit(mui_view_t *p_view) {
    amiibo_detail_view_t *p_amiibo_detail_view = p_view->user_data;
    mui_anim_stop(&p_amiibo_detail_view->name_anim);
}

amiibo_detail_view_t *amiibo_detail_view_create() {
    amiibo_detail_view_t *p_amiibo_detail_view = mui_mem_malloc(sizeof(amiibo_detail_view_t));
    memset(p_amiibo_detail_view, 0, sizeof(amiibo_detail_view_t));

    mui_view_t *p_view = mui_view_create();
    p_view->user_data = p_amiibo_detail_view;
    p_view->draw_cb = amiibo_detail_view_on_draw;
    p_view->input_cb = amiibo_detail_view_on_input;
    p_view->enter_cb = amiibo_detail_view_on_enter;
    p_view->exit_cb = amiibo_detail_view_on_exit;

    p_amiibo_detail_view->p_view = p_view;

    string_init(p_amiibo_detail_view->file_name);

    mui_anim_init(&p_amiibo_detail_view->name_anim);
    mui_anim_set_var(&p_amiibo_detail_view->name_anim, p_amiibo_detail_view);
    mui_anim_set_path_cb(&p_amiibo_detail_view->name_anim, mui_anim_path_text_scroll);
    mui_anim_set_exec_cb(&p_amiibo_detail_view->name_anim, amiibo_detail_view_name_anim_exec);

    return p_amiibo_detail_view;
}

void amiibo_detail_view_free(amiibo_detail_view_t *p_view) {
    mui_anim_stop(&p_view->name_anim);
    string_clear(p_view->file_name);
    mui_view_free(p_view->p_view);
    mui_mem_free(p_view);
}

mui_view_t *amiibo_detail_view_get_view(amiibo_detail_view_t *p_view) { return p_view->p_view; }

void amiibo_detail_view_set_user_data(amiibo_detail_view_t *p_view, void *user_data) { p_view->user_data = user_data; }
void amiibo_detail_view_set_ntag(amiibo_detail_view_t *p_view, ntag_t *ntag) { p_view->ntag = ntag; }