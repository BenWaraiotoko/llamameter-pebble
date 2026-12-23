#pragma once
#include <pebble.h>

// Texte dans la langue de l'app. L'anglais sert à tous ceux qui ne parlent pas français.
#define TR(english, french) (ui_is_french() ? (french) : (english))

// Langue choisie par le téléphone (src/pkjs/settings.js), conservée sur la montre.
// Avant son premier message : celle de la montre.
void ui_load_language(void);
bool ui_is_french(void);
void ui_set_french(bool french);

// Texte sur une ligne ou plus, coupé par « … » s'il ne tient pas dans `frame`.
void ui_draw_text(GContext *ctx, const char *text, const char *font_key, GColor color, GRect frame,
                  GTextAlignment alignment);
