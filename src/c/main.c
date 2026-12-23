#include <pebble.h>
#include "usage.h"

// L'iPhone abandonne après 15 s, plus le démarrage du JS et les nouvelles tentatives d'envoi.
#define RESPONSE_TIMEOUT_MS 25000
#define INBOX_SIZE 512
#define OUTBOX_SIZE 64
#define RING_THICKNESS 10

static Window *s_window;
static StatusBarLayer *s_status_bar;
static Layer *s_canvas;
static AppTimer *s_timeout;

static Usage s_usage;
static bool s_loading;
static UsageStatus s_status;
static int s_http_code;

// MARK: - Textes

static const char *prv_status_title(char *buffer, size_t size) {
  switch (s_status) {
    case StatusNoKey: return "Clé manquante";
    case StatusUnauthorized: return "Clé refusée";
    case StatusOffline: return "Hors ligne";
    case StatusRateLimited: return "Trop de requêtes";
    case StatusFormat: return "Format inconnu";
    case StatusPhoneUnreachable: return "iPhone injoignable";
    case StatusHttp:
      snprintf(buffer, size, "Erreur HTTP %d", s_http_code);
      return buffer;
    default: return "";
  }
}

static const char *prv_status_help(void) {
  switch (s_status) {
    case StatusNoKey: return "Sur l'iPhone, ouvre l'app Pebble puis les réglages de LlamaMeter.";
    case StatusUnauthorized: return "Remplace la clé dans les réglages de LlamaMeter, sur l'iPhone.";
    case StatusOffline: return "L'iPhone ne joint pas ollama.com. Select pour réessayer.";
    case StatusRateLimited: return "Réessaie dans une minute.";
    case StatusFormat: return "L'API d'Ollama a sans doute changé.";
    case StatusPhoneUnreachable: return "Ouvre l'app Pebble sur l'iPhone. Select pour réessayer.";
    default: return "Select pour réessayer.";
  }
}

// MARK: - Dessin

static void prv_draw_text(GContext *ctx, const char *text, const char *font_key, GColor color, GRect frame) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, fonts_get_system_font(font_key), frame,
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

// Anneau et pourcentage ; « – » si la valeur est inconnue ou périmée.
static void prv_draw_ring(GContext *ctx, GRect frame, const UsageWindow *window, time_t now) {
  bool known = window->used != USAGE_UNKNOWN && !usage_window_expired(window, now);

  graphics_context_set_fill_color(ctx, GColorDarkGray);
  graphics_fill_radial(ctx, frame, GOvalScaleModeFitCircle, RING_THICKNESS, 0, TRIG_MAX_ANGLE);
  if (known && window->used > 0) {
    graphics_context_set_fill_color(ctx, usage_color(window->used));
    graphics_fill_radial(ctx, frame, GOvalScaleModeFitCircle, RING_THICKNESS, 0,
                         TRIG_MAX_ANGLE * window->used / USAGE_FULL);
  }

  GFont number_font = fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD);
  GFont unit_font = fonts_get_system_font(FONT_KEY_GOTHIC_18);
  char number[8];
  if (known) snprintf(number, sizeof(number), "%d", usage_percent(window->used));
  else snprintf(number, sizeof(number), "–");

  GRect box = GRect(0, 0, frame.size.w, 40);
  GSize number_size = graphics_text_layout_get_content_size(number, number_font, box,
                                                            GTextOverflowModeFill, GTextAlignmentLeft);
  GSize unit_size = known ? graphics_text_layout_get_content_size("%", unit_font, box,
                                                                  GTextOverflowModeFill, GTextAlignmentLeft)
                          : GSizeZero;
  int gap = known ? 2 : 0;
  int x = frame.origin.x + (frame.size.w - number_size.w - gap - unit_size.w) / 2;
  int y = frame.origin.y + frame.size.h / 2 - 20;

  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, number, number_font, GRect(x, y, number_size.w + 2, 34),
                     GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  if (known) {
    graphics_context_set_text_color(ctx, GColorLightGray);
    graphics_draw_text(ctx, "%", unit_font, GRect(x + number_size.w + gap, y + 10, unit_size.w + 2, 24),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
}

static void prv_draw_quota(GContext *ctx, GRect column, const char *title, const UsageWindow *window, time_t now) {
  const int diameter = 86;
  int x = column.origin.x, y = column.origin.y, w = column.size.w;
  prv_draw_ring(ctx, GRect(x + (w - diameter) / 2, y, diameter, diameter), window, now);
  prv_draw_text(ctx, title, FONT_KEY_GOTHIC_18_BOLD, GColorWhite, GRect(x, y + diameter + 2, w, 22));

  if (usage_window_expired(window, now)) {
    prv_draw_text(ctx, "réinitialisée", FONT_KEY_GOTHIC_18, GColorLightGray, GRect(x, y + diameter + 22, w, 22));
  } else if (window->resets_at) {
    char when[24];
    usage_format_time(when, sizeof(when), window->resets_at, now);
    prv_draw_text(ctx, "jusqu'à", FONT_KEY_GOTHIC_14, GColorLightGray, GRect(x, y + diameter + 23, w, 18));
    prv_draw_text(ctx, when, FONT_KEY_GOTHIC_18, GColorWhite, GRect(x, y + diameter + 37, w, 22));
  }
}

static void prv_draw_credits(GContext *ctx, GRect bounds, time_t now) {
  const int diameter = 86;
  int w = bounds.size.w;
  char text[48];
  prv_draw_ring(ctx, GRect((w - diameter) / 2, 6, diameter, diameter), &s_usage.credits, now);
  prv_draw_text(ctx, s_usage.balance, FONT_KEY_GOTHIC_28_BOLD, GColorWhite, GRect(0, 90, w, 34));

  if (s_usage.allowance[0]) snprintf(text, sizeof(text), "restants sur %s", s_usage.allowance);
  else snprintf(text, sizeof(text), "Aucun crédit inclus");
  prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 121, w, 22));

  if (usage_window_expired(&s_usage.credits, now)) {
    prv_draw_text(ctx, "Période terminée", FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 139, w, 22));
  } else if (s_usage.credits.resets_at) {
    char when[24];
    usage_format_time(when, sizeof(when), s_usage.credits.resets_at, now);
    // « jusqu'à lun. 02:00 », mais « jusqu'au 15 oct. ».
    snprintf(text, sizeof(text), "%s %s", when[0] >= '0' && when[0] <= '9' && !strchr(when, ':') ? "jusqu'au" : "jusqu'à", when);
    prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 139, w, 22));
  }
}

static void prv_draw_footer(GContext *ctx, GRect bounds, time_t now) {
  char when[24], label[24], text[56];
  usage_format_time(when, sizeof(when), s_usage.fetched_at, now);
  GColor color = GColorLightGray;
  if (s_loading) {
    snprintf(text, sizeof(text), "Actualisation…");
  } else if (s_status == StatusOk) {
    snprintf(text, sizeof(text), "Mis à jour : %s", when);
  } else {
    snprintf(text, sizeof(text), "%s · %s", prv_status_title(label, sizeof(label)), when);
    color = GColorChromeYellow;
  }
  prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, color, GRect(4, bounds.size.h - 26, bounds.size.w - 8, 22));
}

static void prv_draw_message(GContext *ctx, GRect bounds) {
  char label[24];
  if (s_loading) {
    prv_draw_text(ctx, "Chargement…", FONT_KEY_GOTHIC_24_BOLD, GColorWhite, GRect(8, 80, bounds.size.w - 16, 32));
    return;
  }
  prv_draw_text(ctx, prv_status_title(label, sizeof(label)), FONT_KEY_GOTHIC_24_BOLD, GColorWhite,
                GRect(8, 44, bounds.size.w - 16, 32));
  prv_draw_text(ctx, prv_status_help(), FONT_KEY_GOTHIC_18, GColorLightGray,
                GRect(12, 80, bounds.size.w - 24, 110));
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  time_t now = time(NULL);

  if (s_usage.plan == PlanNone) {
    prv_draw_message(ctx, bounds);
  } else {
    if (s_usage.plan == PlanQuotas) {
      int half = bounds.size.w / 2;
      prv_draw_quota(ctx, GRect(0, 6, half, 0), "Session", &s_usage.session, now);
      prv_draw_quota(ctx, GRect(half, 6, half, 0), "Semaine", &s_usage.weekly, now);
    } else {
      prv_draw_credits(ctx, bounds, now);
    }
    if (s_usage.purchased[0]) {
      char text[40];
      snprintf(text, sizeof(text), "Crédits achetés : %s", s_usage.purchased);
      prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, bounds.size.h - 46, bounds.size.w, 22));
    }
    prv_draw_footer(ctx, bounds, now);
  }

  // Repère habituel sur Pebble : le bouton du milieu (Select) fait quelque chose.
  if (!s_loading) {
    graphics_context_set_fill_color(ctx, GColorLightGray);
    graphics_fill_circle(ctx, GPoint(bounds.size.w + 2, bounds.size.h / 2 - layer_get_frame(layer).origin.y / 2), 6);
  }
}

// MARK: - Échanges avec l'iPhone

static void prv_finish(UsageStatus status, int http_code) {
  if (s_timeout) app_timer_cancel(s_timeout);
  s_timeout = NULL;
  s_loading = false;
  s_status = status;
  s_http_code = http_code;
  layer_mark_dirty(s_canvas);
}

static void prv_timeout(void *context) {
  s_timeout = NULL;
  prv_finish(StatusPhoneUnreachable, 0);
}

// Affiche l'attente d'une réponse. Au lancement, le JS de l'iPhone interroge l'API de lui-même.
static void prv_wait_for_phone(void) {
  if (!connection_service_peek_pebble_app_connection()) {
    prv_finish(StatusPhoneUnreachable, 0);
    return;
  }
  s_loading = true;
  if (s_timeout) app_timer_cancel(s_timeout);
  s_timeout = app_timer_register(RESPONSE_TIMEOUT_MS, prv_timeout, NULL);
  layer_mark_dirty(s_canvas);
}

static void prv_request_refresh(ClickRecognizerRef recognizer, void *context) {
  if (s_loading) return;
  prv_wait_for_phone();
  if (!s_loading) return;

  DictionaryIterator *message;
  if (app_message_outbox_begin(&message) != APP_MSG_OK) {
    prv_finish(StatusPhoneUnreachable, 0);
    return;
  }
  dict_write_uint8(message, MESSAGE_KEY_REFRESH, 1);
  if (app_message_outbox_send() != APP_MSG_OK) prv_finish(StatusPhoneUnreachable, 0);
}

static int32_t prv_read_int(DictionaryIterator *message, uint32_t key, int32_t fallback) {
  Tuple *tuple = dict_find(message, key);
  return tuple && (tuple->type == TUPLE_INT || tuple->type == TUPLE_UINT) && tuple->length == 4
      ? tuple->value->int32 : fallback;
}

static void prv_read_string(DictionaryIterator *message, uint32_t key, char *buffer, size_t size) {
  Tuple *tuple = dict_find(message, key);
  snprintf(buffer, size, "%s", tuple && tuple->type == TUPLE_CSTRING ? tuple->value->cstring : "");
}

static UsageWindow prv_read_window(DictionaryIterator *message, uint32_t used_key, uint32_t reset_key) {
  return (UsageWindow) {
    .used = prv_read_int(message, used_key, USAGE_UNKNOWN),
    .resets_at = prv_read_int(message, reset_key, 0),
  };
}

static void prv_inbox_received(DictionaryIterator *message, void *context) {
  UsageStatus status = prv_read_int(message, MESSAGE_KEY_STATUS, StatusFormat);
  int32_t account = prv_read_int(message, MESSAGE_KEY_ACCOUNT, 0);

  if (status == StatusOk) {
    s_usage = (Usage) {
      .plan = prv_read_int(message, MESSAGE_KEY_PLAN, PlanNone),
      .account = account,
      .fetched_at = prv_read_int(message, MESSAGE_KEY_FETCHED_AT, 0),
      .session = prv_read_window(message, MESSAGE_KEY_SESSION_USED, MESSAGE_KEY_SESSION_RESET),
      .weekly = prv_read_window(message, MESSAGE_KEY_WEEKLY_USED, MESSAGE_KEY_WEEKLY_RESET),
      .credits = prv_read_window(message, MESSAGE_KEY_CREDITS_USED, MESSAGE_KEY_CREDITS_RESET),
    };
    prv_read_string(message, MESSAGE_KEY_CREDITS_BALANCE, s_usage.balance, sizeof(s_usage.balance));
    prv_read_string(message, MESSAGE_KEY_CREDITS_ALLOWANCE, s_usage.allowance, sizeof(s_usage.allowance));
    prv_read_string(message, MESSAGE_KEY_PURCHASED, s_usage.purchased, sizeof(s_usage.purchased));
    usage_save(&s_usage);
  } else if (s_usage.plan != PlanNone && s_usage.account != account) {
    // Clé supprimée ou remplacée : la dernière mesure appartient à un autre compte.
    s_usage = (Usage) { .plan = PlanNone };
    usage_delete();
  }
  prv_finish(status, prv_read_int(message, MESSAGE_KEY_HTTP_CODE, 0));
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Message perdu : %d", reason);
}

static void prv_outbox_failed(DictionaryIterator *message, AppMessageResult reason, void *context) {
  prv_finish(StatusPhoneUnreachable, 0);
}

// À la reconnexion, l'app Pebble relance le JS, qui interroge l'API : il suffit d'attendre.
static void prv_connection_changed(bool connected) {
  if (connected && s_status == StatusPhoneUnreachable) prv_wait_for_phone();
  else if (!connected && s_loading) prv_finish(StatusPhoneUnreachable, 0);
}

// MARK: - Cycle de vie

// Les textes dépendent de l'heure (reset passé, « aujourd'hui »).
static void prv_minute_tick(struct tm *tick_time, TimeUnits units_changed) {
  layer_mark_dirty(s_canvas);
}

static void prv_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_request_refresh);
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_status_bar = status_bar_layer_create();
  status_bar_layer_set_colors(s_status_bar, GColorBlack, GColorWhite);
  layer_add_child(root, status_bar_layer_get_layer(s_status_bar));

  s_canvas = layer_create(GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  status_bar_layer_destroy(s_status_bar);
}

static void prv_init(void) {
  usage_load(&s_usage);

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, prv_click_config);
  window_set_window_handlers(s_window, (WindowHandlers) { .load = prv_window_load, .unload = prv_window_unload });
  window_stack_push(s_window, true);

  app_message_register_inbox_received(prv_inbox_received);
  app_message_register_inbox_dropped(prv_inbox_dropped);
  app_message_register_outbox_failed(prv_outbox_failed);
  app_message_open(INBOX_SIZE, OUTBOX_SIZE);

  connection_service_subscribe((ConnectionHandlers) { .pebble_app_connection_handler = prv_connection_changed });
  tick_timer_service_subscribe(MINUTE_UNIT, prv_minute_tick);
  prv_wait_for_phone();
}

static void prv_deinit(void) {
  usage_update_glance(&s_usage);
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
