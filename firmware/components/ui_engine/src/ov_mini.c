/* SPDX-License-Identifier: GPL-3.0-or-later
 * Mini menu over the ride page: two by two buttons. Shared by the PC preview and app/. */
#include "ov_ui_priv.h"

static lv_obj_t *s_mini, *s_item[OV_MINI_COUNT], *s_note;
static int s_sel;
static ov_mini_cb_t s_cb;

bool ov_mini_is_open(void) { return s_mini != NULL; }

void ov_mini_close(void)
{
    if (s_mini) lv_obj_delete(s_mini);
    s_mini = NULL;
}

static void refresh(void)
{
    for (int i = 0; i < OV_MINI_COUNT; i++) {
        lv_obj_t *text = lv_obj_get_child(s_item[i], 0);
        lv_obj_remove_style(s_item[i], &ov_st.fill_accent, 0);
        lv_obj_remove_style(s_item[i], &ov_st.fill_surface, 0);
        lv_obj_remove_style(text, &ov_st.on_accent, 0);
        lv_obj_remove_style(text, &ov_st.text, 0);
        lv_obj_add_style(s_item[i], i == s_sel ? &ov_st.fill_accent : &ov_st.fill_surface, 0);
        lv_obj_add_style(text, i == s_sel ? &ov_st.on_accent : &ov_st.text, 0);
    }
}

void ov_mini_note(const char *text)
{
    if (!s_mini) return;
    lv_label_set_text(s_note, text);
    lv_obj_remove_flag(s_note, LV_OBJ_FLAG_HIDDEN);
}

static void activate(int item)
{
    s_sel = item;
    refresh();
    s_cb((ov_mini_item_t)item);
}

static void click_cb(lv_event_t *e)
{
    /* the callback may delete the menu, and with it the button being clicked */
    lv_indev_wait_release(lv_indev_active());
    activate((int)(intptr_t)lv_event_get_user_data(e));
}

void ov_mini_next(void)
{
    if (!s_mini) return;
    s_sel = (s_sel + 1) % OV_MINI_COUNT;
    refresh();
}

void ov_mini_select(void)
{
    if (s_mini) activate(s_sel);
}

void ov_mini_open(ov_mini_cb_t cb)
{
    static const char *const text[OV_MINI_COUNT] = { LV_SYMBOL_HOME "  Home", LV_SYMBOL_GPS "  Percorsi",
                                                     LV_SYMBOL_PLAY "  Riprendi", LV_SYMBOL_STOP "  Stop" };
    ov_mini_close();
    s_cb = cb;
    s_mini = ov_box(lv_layer_top(), 0, 0, 240, 136);
    lv_obj_add_flag(s_mini, LV_OBJ_FLAG_CLICKABLE);       /* taps do not reach the page below */
    lv_obj_add_style(s_mini, &ov_st.screen, 0);
    for (int i = 0; i < OV_MINI_COUNT; i++) {
        lv_obj_t *b = s_item[i] = ov_box(s_mini, 4 + (i % 2) * 118, 4 + (i / 2) * 56, 114, 52);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(ov_label(b, &lv_font_montserrat_14, &ov_st.text, text[i]));
        lv_obj_add_event_cb(b, click_cb, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    }
    s_note = ov_label(s_mini, &lv_font_montserrat_14, &ov_st.muted, "");
    lv_obj_align(s_note, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_add_flag(s_note, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_style(ov_box(s_mini, 0, 135, 240, 1), &ov_st.line, 0);
    s_sel = OV_MINI_RESUME;
    refresh();
}
