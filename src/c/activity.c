#include "activity.h"
#include "ui.h"

// À incrémenter si `ActivitySummary` ou `ModelShare` change : une ancienne mesure est alors ignorée.
#define STORAGE_VERSION 1

// Une valeur conservée ne peut pas dépasser 256 octets, d'où trois clés. 1 et 2 : usage.c.
enum { PersistKeyVersion = 10, PersistKeySummary = 11, PersistKeyRecent = 12, PersistKeyMonth = 13 };

// MARK: - Stockage

static bool prv_load(uint32_t key, void *data, size_t size) {
  return persist_read_data(key, data, size) == (int)size;
}

void activity_load(Activity *activity) {
  if (persist_read_int(PersistKeyVersion) == STORAGE_VERSION
      && prv_load(PersistKeySummary, &activity->summary, sizeof(activity->summary))
      && prv_load(PersistKeyRecent, activity->recent, sizeof(activity->recent))
      && prv_load(PersistKeyMonth, activity->month, sizeof(activity->month))) return;
  memset(activity, 0, sizeof(*activity));
}

static void prv_save(const Activity *activity) {
  persist_write_data(PersistKeySummary, &activity->summary, sizeof(activity->summary));
  persist_write_data(PersistKeyRecent, activity->recent, sizeof(activity->recent));
  persist_write_data(PersistKeyMonth, activity->month, sizeof(activity->month));
  persist_write_int(PersistKeyVersion, STORAGE_VERSION);
}

void activity_clear(Activity *activity) {
  memset(activity, 0, sizeof(*activity));
  persist_delete(PersistKeyVersion);
  persist_delete(PersistKeySummary);
  persist_delete(PersistKeyRecent);
  persist_delete(PersistKeyMonth);
}

// MARK: - Message de l'iPhone

static bool prv_read_int(DictionaryIterator *message, uint32_t key, int32_t *value) {
  Tuple *tuple = dict_find(message, key);
  if (!tuple || (tuple->type != TUPLE_INT && tuple->type != TUPLE_UINT) || tuple->length != 4) return false;
  *value = tuple->value->int32;
  return true;
}

static bool prv_read_bytes(DictionaryIterator *message, uint32_t key, void *data, size_t size) {
  Tuple *tuple = dict_find(message, key);
  if (!tuple || tuple->type != TUPLE_BYTE_ARRAY || tuple->length != size) return false;
  memcpy(data, tuple->value->data, size);
  return true;
}

static bool prv_read_models(DictionaryIterator *message, uint32_t key, ModelShare *models) {
  if (!prv_read_bytes(message, key, models, sizeof(ModelShare) * ACTIVITY_MODELS)) return false;
  for (int i = 0; i < ACTIVITY_MODELS; i++) models[i].name[ACTIVITY_NAME_SIZE - 1] = '\0';
  return true;
}

bool activity_read(Activity *activity, DictionaryIterator *message) {
  // Statique : trop gros pour la pile, limitée à 2 Ko.
  static Activity received;
  memset(&received, 0, sizeof(received));
  ActivitySummary *summary = &received.summary;

  if (!prv_read_int(message, MESSAGE_KEY_ACCOUNT, &summary->account)
      || !prv_read_int(message, MESSAGE_KEY_FETCHED_AT, &summary->fetched_at)
      || !prv_read_int(message, MESSAGE_KEY_ACTIVITY_WEEKDAY, &summary->weekday)
      || !prv_read_int(message, MESSAGE_KEY_ACTIVITY_TOTAL, &summary->total)
      || !prv_read_int(message, MESSAGE_KEY_ACTIVITY_HAS_MODELS, &summary->has_models)
      || !prv_read_bytes(message, MESSAGE_KEY_ACTIVITY_DAYS, summary->days, sizeof(summary->days))) return false;
  if (summary->has_models
      && !(prv_read_models(message, MESSAGE_KEY_MODELS_RECENT, received.recent)
           && prv_read_models(message, MESSAGE_KEY_MODELS_MONTH, received.month))) return false;

  *activity = received;
  prv_save(activity);
  return true;
}

// MARK: - Nombres

// « 842 », « 1,2k » (« 1.2k » en anglais), « 12k », « 3,4M » : tient au-dessus d'une barre.
static void prv_format_short(char *buffer, size_t size, uint32_t value) {
  if (value < 1000) {
    snprintf(buffer, size, "%d", (int)value);
    return;
  }
  bool millions = value >= 1000000;
  int tenths = value / (millions ? 100000 : 100);
  const char *unit = millions ? "M" : "k";
  if (tenths < 100) snprintf(buffer, size, "%d%s%d%s", tenths / 10, TR(".", ","), tenths % 10, unit);
  else snprintf(buffer, size, "%d%s", tenths / 10, unit);
}

// « 1 217 », ou « 1,217 » en anglais.
static void prv_format_full(char *buffer, size_t size, uint32_t value) {
  int millions = value / 1000000, thousands = value / 1000 % 1000, units = value % 1000;
  const char *separator = TR(",", " ");
  if (millions) snprintf(buffer, size, "%d%s%03d%s%03d", millions, separator, thousands, separator, units);
  else if (thousands) snprintf(buffer, size, "%d%s%03d", thousands, separator, units);
  else snprintf(buffer, size, "%d", units);
}

// MARK: - Dessin

static void prv_draw_title(GContext *ctx, GRect bounds, const char *title) {
  ui_draw_text(ctx, title, FONT_KEY_GOTHIC_18_BOLD, GColorWhite, GRect(0, -2, bounds.size.w, 22), GTextAlignmentCenter);
}

static void prv_draw_empty(GContext *ctx, GRect bounds, const char *text) {
  ui_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorLightGray, GRect(12, 76, bounds.size.w - 24, 66), GTextAlignmentCenter);
}

void activity_draw_days(GContext *ctx, GRect bounds, const Activity *activity) {
  static const char *const DAYS_FR[] = { "dim", "lun", "mar", "mer", "jeu", "ven", "sam" };
  static const char *const DAYS_EN[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  const int column = 24, bar_width = 16, baseline = 140, max_height = 98;
  const int left = (bounds.size.w - column * ACTIVITY_DAYS) / 2;
  const ActivitySummary *summary = &activity->summary;
  char text[48], number[16];

  prv_draw_title(ctx, bounds, TR("Requests per day", "Requêtes par jour"));

  uint32_t max = 1;
  for (int i = 0; i < ACTIVITY_DAYS; i++) if (summary->days[i] > max) max = summary->days[i];

  graphics_context_set_fill_color(ctx, GColorDarkGray);
  graphics_fill_rect(ctx, GRect(left, baseline, column * ACTIVITY_DAYS, 1), 0, GCornerNone);

  for (int i = 0; i < ACTIVITY_DAYS; i++) {
    uint32_t requests = summary->days[i];
    bool today = i == ACTIVITY_DAYS - 1;
    int x = left + i * column;
    int height = (uint64_t)requests * max_height / max;
    if (requests && height < 2) height = 2;

    // Le jour en cours est incomplet : plus sombre, pour ne pas le lire comme une baisse.
    graphics_context_set_fill_color(ctx, today ? GColorCobaltBlue : GColorPictonBlue);
    graphics_fill_rect(ctx, GRect(x + (column - bar_width) / 2, baseline - height, bar_width, height),
                       height > 6 ? 3 : 0, GCornersTop);

    prv_format_short(number, sizeof(number), requests);
    ui_draw_text(ctx, number, FONT_KEY_GOTHIC_14, requests ? GColorWhite : GColorLightGray,
                 GRect(x - 4, baseline - height - 18, column + 8, 16), GTextAlignmentCenter);
    int weekday = (summary->weekday - (ACTIVITY_DAYS - 1 - i) + 7 * 2) % 7;
    ui_draw_text(ctx, TR(DAYS_EN, DAYS_FR)[weekday], today ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_14,
                 today ? GColorWhite : GColorLightGray, GRect(x - 2, baseline, column + 4, 16), GTextAlignmentCenter);
  }

  prv_format_full(number, sizeof(number), summary->total);
  // « 0 requests », mais « 0 requête ».
  if (ui_is_french()) snprintf(text, sizeof(text), "%s requête%s en 30 jours", number, summary->total > 1 ? "s" : "");
  else snprintf(text, sizeof(text), "%s request%s in 30 days", number, summary->total == 1 ? "" : "s");
  ui_draw_text(ctx, text, FONT_KEY_GOTHIC_18, GColorWhite, GRect(0, 158, bounds.size.w, 22), GTextAlignmentCenter);
}

void activity_draw_models(GContext *ctx, GRect bounds, const Activity *activity, bool month) {
  const ModelShare *models = month ? activity->month : activity->recent;
  const int left = 8, width = bounds.size.w - 2 * left, row_height = 32, side = 46;
  const int bar_width = width - side;

  prv_draw_title(ctx, bounds, month ? TR("Models · 30 days", "Modèles · 30 jours") : TR("Models · 7 days", "Modèles · 7 jours"));
  if (!activity->summary.has_models) {
    prv_draw_empty(ctx, bounds, TR("Ollama didn't send the breakdown by model.",
                               "Ollama n'a pas transmis le détail par modèle."));
    return;
  }
  if (!models[0].requests) {
    prv_draw_empty(ctx, bounds, TR("No requests in this period.", "Aucune requête sur cette période."));
    return;
  }

  for (int i = 0; i < ACTIVITY_MODELS && models[i].requests; i++) {
    const ModelShare *model = &models[i];
    int y = 20 + i * row_height;
    int share = model->share > 10000 ? 10000 : model->share;
    char text[16];

    ui_draw_text(ctx, model->name[0] ? model->name : TR("Others", "Autres"), FONT_KEY_GOTHIC_18, GColorWhite,
                 GRect(left, y, width - side - 2, 22), GTextAlignmentLeft);
    if (share < 50) snprintf(text, sizeof(text), TR("<1%%", "<1 %%"));
    else snprintf(text, sizeof(text), TR("%d%%", "%d %%"), (share + 50) / 100);
    ui_draw_text(ctx, text, FONT_KEY_GOTHIC_18_BOLD, GColorWhite,
                 GRect(left + bar_width, y, side, 22), GTextAlignmentRight);
    prv_format_short(text, sizeof(text), model->requests);
    ui_draw_text(ctx, text, FONT_KEY_GOTHIC_14, GColorLightGray,
                 GRect(left + bar_width, y + 16, side, 16), GTextAlignmentRight);

    int filled = bar_width * share / 10000;
    graphics_context_set_fill_color(ctx, GColorDarkGray);
    graphics_fill_rect(ctx, GRect(left, y + 23, bar_width, 5), 2, GCornersAll);
    graphics_context_set_fill_color(ctx, GColorPictonBlue);
    graphics_fill_rect(ctx, GRect(left, y + 23, filled < 3 ? 3 : filled, 5), filled < 5 ? 0 : 2, GCornersAll);
  }
}
