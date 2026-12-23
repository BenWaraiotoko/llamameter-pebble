#include <pebble.h>
#include "activity.h"
#include "ui.h"
#include "usage.h"

// L'iPhone abandonne après 15 s pour les quotas et 2 × 10 s pour l'activité, plus le démarrage du JS
// et les nouvelles tentatives d'envoi.
#define RESPONSE_TIMEOUT_MS 25000
#define INBOX_SIZE 1024
#define OUTBOX_SIZE 64
#define RING_THICKNESS 10

typedef enum { PageQuotas, PageDays, PageModelsRecent, PageModelsMonth, PageCount } Page;

// Une actualisation reçoit deux messages : les quotas, puis l'activité.
typedef struct {
  bool loading;
  UsageStatus status;
  int http_code;
} Request;

static Window *s_window;
static StatusBarLayer *s_status_bar;
static Layer *s_page_dots;
static Layer *s_canvas;
static AppTimer *s_timeout;
static GBitmap *s_logo;
static Page s_page;

static Usage s_usage;
static Activity s_activity;
static Request s_usage_request;
static Request s_activity_request;

// MARK: - Textes

static const char *prv_status_title(const Request *request, char *buffer, size_t size) {
  switch (request->status) {
    case StatusNoKey: return TR("API key missing", "Clé manquante");
    case StatusUnauthorized: return TR("API key rejected", "Clé refusée");
    case StatusOffline: return TR("Offline", "Hors ligne");
    case StatusRateLimited: return TR("Too many requests", "Trop de requêtes");
    case StatusFormat: return TR("Unknown format", "Format inconnu");
    case StatusPhoneUnreachable: return TR("Phone unreachable", "Tél. injoignable");
    case StatusHttp:
      snprintf(buffer, size, TR("HTTP error %d", "Erreur HTTP %d"), request->http_code);
      return buffer;
    default: return "";
  }
}

static const char *prv_status_help(const Request *request) {
  switch (request->status) {
    case StatusNoKey:
      return TR("On your phone, open the Pebble app, then LlamaMeter's settings.",
                "Sur le téléphone, ouvre l'app Pebble puis les réglages de LlamaMeter.");
    case StatusUnauthorized:
      return TR("Replace the key in LlamaMeter's settings, on your phone.",
                "Remplace la clé dans les réglages de LlamaMeter, sur le téléphone.");
    case StatusOffline:
      return TR("Your phone can't reach ollama.com. Press Select to retry.",
                "Le téléphone ne joint pas ollama.com. Select pour réessayer.");
    case StatusRateLimited:
      return TR("Try again in a minute.", "Réessaie dans une minute.");
    case StatusFormat:
      return TR("Ollama's API has probably changed.", "L'API d'Ollama a sans doute changé.");
    case StatusPhoneUnreachable:
      return TR("Open the Pebble app on your phone. Press Select to retry.",
                "Ouvre l'app Pebble sur le téléphone. Select pour réessayer.");
    default:
      return TR("Press Select to retry.", "Select pour réessayer.");
  }
}

// MARK: - Dessin

static void prv_draw_text(GContext *ctx, const char *text, const char *font_key, GColor color, GRect frame) {
  ui_draw_text(ctx, text, font_key, color, frame, GTextAlignmentCenter);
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
    prv_draw_text(ctx, TR("has reset", "réinitialisée"), FONT_KEY_GOTHIC_18, GColorLightGray, GRect(x, y + diameter + 22, w, 22));
  } else if (window->resets_at) {
    char when[24];
    usage_format_time(when, sizeof(when), window->resets_at, now);
    prv_draw_text(ctx, TR("resets", "jusqu'à"), FONT_KEY_GOTHIC_14, GColorLightGray, GRect(x, y + diameter + 23, w, 18));
    prv_draw_text(ctx, when, FONT_KEY_GOTHIC_18, GColorWhite, GRect(x, y + diameter + 37, w, 22));
  }
}

static void prv_draw_credits(GContext *ctx, GRect bounds, time_t now) {
  const int diameter = 86;
  int w = bounds.size.w;
  char text[48];
  prv_draw_ring(ctx, GRect((w - diameter) / 2, 6, diameter, diameter), &s_usage.credits, now);
  prv_draw_text(ctx, s_usage.balance, FONT_KEY_GOTHIC_28_BOLD, GColorWhite, GRect(0, 90, w, 34));

  if (s_usage.allowance[0]) snprintf(text, sizeof(text), TR("left of %s", "restants sur %s"), s_usage.allowance);
  else snprintf(text, sizeof(text), "%s", TR("No included credits", "Aucun crédit inclus"));
  prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 121, w, 22));

  if (usage_window_expired(&s_usage.credits, now)) {
    prv_draw_text(ctx, TR("Period ended", "Période terminée"), FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 139, w, 22));
  } else if (s_usage.credits.resets_at) {
    char when[24];
    usage_format_time(when, sizeof(when), s_usage.credits.resets_at, now);
    // « jusqu'à lun. 02:00 », mais « jusqu'au 15 oct. ».
    bool is_date = when[0] >= '0' && when[0] <= '9' && !strchr(when, ':');
    snprintf(text, sizeof(text), "%s %s", TR("until", is_date ? "jusqu'au" : "jusqu'à"), when);
    prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, 139, w, 22));
  }
}

static void prv_draw_footer(GContext *ctx, GRect bounds, const Request *request, time_t fetched_at, time_t now) {
  char when[24], label[24], text[56];
  usage_format_time(when, sizeof(when), fetched_at, now);
  GColor color = GColorLightGray;
  if (request->loading) {
    snprintf(text, sizeof(text), "%s", TR("Refreshing…", "Actualisation…"));
  } else if (request->status == StatusOk) {
    snprintf(text, sizeof(text), TR("Updated: %s", "Mis à jour : %s"), when);
  } else {
    snprintf(text, sizeof(text), "%s · %s", prv_status_title(request, label, sizeof(label)), when);
    color = GColorChromeYellow;
  }
  prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, color, GRect(0, bounds.size.h - 26, bounds.size.w, 22));
}

static void prv_draw_message(GContext *ctx, GRect bounds, const Request *request) {
  char label[24];
  GRect logo = gbitmap_get_bounds(s_logo);
  logo.origin = GPoint((bounds.size.w - logo.size.w) / 2, request->loading ? 38 : 0);
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, s_logo, logo);
  if (request->loading) {
    prv_draw_text(ctx, TR("Loading…", "Chargement…"), FONT_KEY_GOTHIC_24_BOLD, GColorWhite, GRect(8, 116, bounds.size.w - 16, 32));
    return;
  }
  prv_draw_text(ctx, prv_status_title(request, label, sizeof(label)), FONT_KEY_GOTHIC_24_BOLD, GColorWhite,
                GRect(8, 74, bounds.size.w - 16, 32));
  prv_draw_text(ctx, prv_status_help(request), FONT_KEY_GOTHIC_18, GColorLightGray,
                GRect(12, 106, bounds.size.w - 24, 92));
}

static void prv_draw_usage(GContext *ctx, GRect bounds, time_t now) {
  if (s_usage.plan == PlanQuotas) {
    int half = bounds.size.w / 2;
    prv_draw_quota(ctx, GRect(0, 6, half, 0), "Session", &s_usage.session, now);
    prv_draw_quota(ctx, GRect(half, 6, half, 0), TR("Week", "Semaine"), &s_usage.weekly, now);
  } else {
    prv_draw_credits(ctx, bounds, now);
  }
  if (s_usage.purchased[0]) {
    char text[40];
    snprintf(text, sizeof(text), TR("Purchased credits: %s", "Crédits achetés : %s"), s_usage.purchased);
    prv_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(0, bounds.size.h - 46, bounds.size.w, 22));
  }
}

static void prv_canvas_update(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  time_t now = time(NULL);
  // Les quotas en échec, l'activité n'est pas demandée : c'est leur erreur qui l'explique.
  bool usage_page = s_page == PageQuotas;
  const Request *request = usage_page || s_usage_request.loading || s_usage_request.status != StatusOk
      ? &s_usage_request : &s_activity_request;
  time_t fetched_at = usage_page ? s_usage.fetched_at : s_activity.summary.fetched_at;

  if (!fetched_at) {
    prv_draw_message(ctx, bounds, request);
  } else {
    switch (s_page) {
      case PageDays: activity_draw_days(ctx, bounds, &s_activity); break;
      case PageModelsRecent: activity_draw_models(ctx, bounds, &s_activity, false); break;
      case PageModelsMonth: activity_draw_models(ctx, bounds, &s_activity, true); break;
      default: prv_draw_usage(ctx, bounds, now); break;
    }
    prv_draw_footer(ctx, bounds, request, fetched_at, now);
  }

  // Repère habituel sur Pebble : le bouton du milieu (Select) fait quelque chose.
  if (!s_usage_request.loading && !s_activity_request.loading) {
    graphics_context_set_fill_color(ctx, GColorLightGray);
    graphics_fill_circle(ctx, GPoint(bounds.size.w + 2, bounds.size.h / 2 - layer_get_frame(layer).origin.y / 2), 6);
  }
}

// Un point par écran, dans la barre d'état.
static void prv_page_dots_update(Layer *layer, GContext *ctx) {
  for (int i = 0; i < PageCount; i++) {
    graphics_context_set_fill_color(ctx, i == (int)s_page ? GColorWhite : GColorDarkGray);
    graphics_fill_circle(ctx, GPoint(3 + i * 8, 3), 2);
  }
}

// MARK: - Navigation

static void prv_show_page(int page) {
  if (page < 0 || page >= PageCount) return;
  s_page = page;
  layer_mark_dirty(s_canvas);
  layer_mark_dirty(s_page_dots);
}

static void prv_previous_page(ClickRecognizerRef recognizer, void *context) { prv_show_page((int)s_page - 1); }

static void prv_next_page(ClickRecognizerRef recognizer, void *context) { prv_show_page((int)s_page + 1); }

// MARK: - Échanges avec l'iPhone

static void prv_cancel_timeout(void) {
  if (s_timeout) app_timer_cancel(s_timeout);
  s_timeout = NULL;
}

// L'étape en cours échoue ; si ce sont les quotas, l'activité n'arrivera pas non plus.
static void prv_phone_unreachable(void) {
  prv_cancel_timeout();
  if (s_usage_request.loading) s_usage_request.status = StatusPhoneUnreachable;
  else if (s_activity_request.loading) s_activity_request.status = StatusPhoneUnreachable;
  s_usage_request.loading = false;
  s_activity_request.loading = false;
  layer_mark_dirty(s_canvas);
}

static void prv_timeout(void *context) {
  s_timeout = NULL;
  prv_phone_unreachable();
}

static void prv_restart_timeout(void) {
  prv_cancel_timeout();
  s_timeout = app_timer_register(RESPONSE_TIMEOUT_MS, prv_timeout, NULL);
}

// Affiche l'attente d'une réponse. Au lancement, le JS de l'iPhone interroge l'API de lui-même.
static void prv_wait_for_phone(void) {
  s_usage_request.loading = true;
  s_activity_request.loading = true;
  if (!connection_service_peek_pebble_app_connection()) {
    prv_phone_unreachable();
    return;
  }
  prv_restart_timeout();
  layer_mark_dirty(s_canvas);
}

static void prv_request_refresh(ClickRecognizerRef recognizer, void *context) {
  if (s_usage_request.loading || s_activity_request.loading) return;
  prv_wait_for_phone();
  if (!s_usage_request.loading) return;

  DictionaryIterator *message;
  if (app_message_outbox_begin(&message) != APP_MSG_OK) {
    prv_phone_unreachable();
    return;
  }
  dict_write_uint8(message, MESSAGE_KEY_REFRESH, 1);
  if (app_message_outbox_send() != APP_MSG_OK) prv_phone_unreachable();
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

static void prv_receive_usage(DictionaryIterator *message) {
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
  if (s_activity.summary.account != account) activity_clear(&s_activity);

  s_usage_request = (Request) { .status = status, .http_code = prv_read_int(message, MESSAGE_KEY_HTTP_CODE, 0) };
  // L'activité suit des quotas réussis, et seulement eux.
  s_activity_request.loading = status == StatusOk;
  if (s_activity_request.loading) prv_restart_timeout();
  else prv_cancel_timeout();
}

static void prv_receive_activity(DictionaryIterator *message) {
  UsageStatus status = prv_read_int(message, MESSAGE_KEY_ACTIVITY_STATUS, StatusFormat);
  if (status == StatusOk && !activity_read(&s_activity, message)) status = StatusFormat;
  s_activity_request = (Request) { .status = status, .http_code = prv_read_int(message, MESSAGE_KEY_HTTP_CODE, 0) };
  if (!s_usage_request.loading) prv_cancel_timeout();
}

static void prv_inbox_received(DictionaryIterator *message, void *context) {
  ui_set_french(prv_read_int(message, MESSAGE_KEY_LANGUAGE, ui_is_french()));
  if (dict_find(message, MESSAGE_KEY_ACTIVITY_STATUS)) prv_receive_activity(message);
  else prv_receive_usage(message);
  layer_mark_dirty(s_canvas);
}

static void prv_inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_ERROR, "Message perdu : %d", reason);
}

static void prv_outbox_failed(DictionaryIterator *message, AppMessageResult reason, void *context) {
  prv_phone_unreachable();
}

// À la reconnexion, l'app Pebble relance le JS, qui interroge l'API : il suffit d'attendre.
static void prv_connection_changed(bool connected) {
  if (!connected) {
    if (s_usage_request.loading || s_activity_request.loading) prv_phone_unreachable();
  } else if (s_usage_request.status == StatusPhoneUnreachable || s_activity_request.status == StatusPhoneUnreachable) {
    prv_wait_for_phone();
  }
}

// MARK: - Cycle de vie

// Les textes dépendent de l'heure (reset passé, « aujourd'hui »).
static void prv_minute_tick(struct tm *tick_time, TimeUnits units_changed) {
  layer_mark_dirty(s_canvas);
}

static void prv_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_request_refresh);
  window_single_click_subscribe(BUTTON_ID_UP, prv_previous_page);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_next_page);
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  s_status_bar = status_bar_layer_create();
  status_bar_layer_set_colors(s_status_bar, GColorBlack, GColorWhite);
  layer_add_child(root, status_bar_layer_get_layer(s_status_bar));

  s_logo = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_LOGO);

  s_page_dots = layer_create(GRect(bounds.size.w - 36, STATUS_BAR_LAYER_HEIGHT / 2 - 3, 31, 7));
  layer_set_update_proc(s_page_dots, prv_page_dots_update);
  layer_add_child(root, s_page_dots);

  s_canvas = layer_create(GRect(0, STATUS_BAR_LAYER_HEIGHT, bounds.size.w, bounds.size.h - STATUS_BAR_LAYER_HEIGHT));
  layer_set_update_proc(s_canvas, prv_canvas_update);
  layer_add_child(root, s_canvas);
}

static void prv_window_unload(Window *window) {
  layer_destroy(s_canvas);
  layer_destroy(s_page_dots);
  gbitmap_destroy(s_logo);
  status_bar_layer_destroy(s_status_bar);
}

static void prv_init(void) {
  ui_load_language();
  usage_load(&s_usage);
  activity_load(&s_activity);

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
