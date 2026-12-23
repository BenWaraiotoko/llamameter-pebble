#include "ui.h"

// Autres clés : 1 et 2 dans usage.c, 10 à 13 dans activity.c.
enum { PersistKeyFrench = 20 };

static bool s_french;

void ui_load_language(void) {
  s_french = persist_exists(PersistKeyFrench) ? persist_read_bool(PersistKeyFrench)
                                              : strncmp(i18n_get_system_locale(), "fr", 2) == 0;
}

bool ui_is_french(void) {
  return s_french;
}

void ui_set_french(bool french) {
  if (french != s_french || !persist_exists(PersistKeyFrench)) persist_write_bool(PersistKeyFrench, french);
  s_french = french;
}

void ui_draw_text(GContext *ctx, const char *text, const char *font_key, GColor color, GRect frame,
                  GTextAlignment alignment) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, fonts_get_system_font(font_key), frame,
                     GTextOverflowModeTrailingEllipsis, alignment, NULL);
}
