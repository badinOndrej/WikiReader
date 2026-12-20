#ifndef WIKI_READER_UI_H
#define WIKI_READER_UI_H

#include <string>

void ui_show_status_banner(const std::string &msg);
void ui_draw_current_screen(bool full_refresh);
void ui_refresh_status_bar_if_changed();
void ui_refresh_image_viewer_frame(bool fast_a2 = false);
bool ui_apply_image_viewer_drag(double start_pan_x, double start_pan_y, int dx, int dy);

void ui_handle_tap(int x, int y);
void ui_handle_long_press(int x, int y);
void ui_handle_prev_key();
void ui_handle_next_key();
void ui_handle_back_key();

void ui_open_search_keyboard(bool prefill = true);
void ui_open_find_keyboard();
void ui_open_custom_lang_keyboard();

#endif // WIKI_READER_UI_H
