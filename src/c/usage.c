#include "ui.h"
#include "usage.h"

// À incrémenter si la structure `Usage` change : une ancienne mesure est alors ignorée.
#define STORAGE_VERSION 1

enum { PersistKeyVersion = 1, PersistKeyUsage = 2 };

bool usage_load(Usage *usage) {
  *usage = (Usage) { .plan = PlanNone };
  if (persist_read_int(PersistKeyVersion) != STORAGE_VERSION) return false;
  Usage stored;
  if (persist_read_data(PersistKeyUsage, &stored, sizeof(stored)) != (int)sizeof(stored)) return false;
  *usage = stored;
  return usage->plan != PlanNone;
}

void usage_save(const Usage *usage) {
  persist_write_data(PersistKeyUsage, usage, sizeof(*usage));
  persist_write_int(PersistKeyVersion, STORAGE_VERSION);
}

void usage_delete(void) {
  persist_delete(PersistKeyUsage);
}

bool usage_window_expired(const UsageWindow *window, time_t now) {
  return window->resets_at != 0 && window->resets_at <= now;
}

int usage_percent(int32_t used) {
  return (used + 50) / 100;
}

GColor usage_color(int32_t used) {
  if (used < 7000) return GColorMediumAquamarine;
  if (used < 9000) return GColorChromeYellow;
  return GColorRed;
}

void usage_format_time(char *buffer, size_t size, time_t time, time_t now) {
  static const char *const DAYS_FR[] = { "dim.", "lun.", "mar.", "mer.", "jeu.", "ven.", "sam." };
  static const char *const DAYS_EN[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  static const char *const MONTHS_FR[] = { "janv.", "févr.", "mars", "avr.", "mai", "juin",
                                           "juil.", "août", "sept.", "oct.", "nov.", "déc." };
  static const char *const MONTHS_EN[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  // localtime() réutilise le même tampon à chaque appel.
  struct tm today = *localtime(&now);
  struct tm day = *localtime(&time);

  char clock[12];
  strftime(clock, sizeof(clock), clock_is_24h_style() ? "%H:%M" : "%I:%M %p", &day);
  // « 3:00 PM », sans le zéro que `%I` ajoute.
  if (!clock_is_24h_style() && clock[0] == '0') memmove(clock, clock + 1, strlen(clock));

  int32_t distance = time > now ? time - now : now - time;
  if (day.tm_year == today.tm_year && day.tm_yday == today.tm_yday) {
    snprintf(buffer, size, "%s", clock);
  } else if (distance < 6 * SECONDS_PER_DAY) {
    snprintf(buffer, size, "%s %s", TR(DAYS_EN, DAYS_FR)[day.tm_wday], clock);
  } else if (ui_is_french()) {
    snprintf(buffer, size, "%d %s", day.tm_mday, MONTHS_FR[day.tm_mon]);
  } else {
    snprintf(buffer, size, "%s %d", MONTHS_EN[day.tm_mon], day.tm_mday);
  }
}

// MARK: - Menu de la montre

static void prv_add_slice(AppGlanceReloadSession *session, const char *text, time_t expires_at) {
  AppGlanceResult result = app_glance_add_slice(session, (AppGlanceSlice) {
    .layout = {
      .icon = APP_GLANCE_SLICE_DEFAULT_ICON,
      .subtitle_template_string = text,
    },
    .expiration_time = expires_at ? expires_at : APP_GLANCE_SLICE_NO_EXPIRATION,
  });
  if (result != APP_GLANCE_RESULT_SUCCESS) APP_LOG(APP_LOG_LEVEL_ERROR, "Glance : erreur %d", result);
}

static bool prv_is_current(const UsageWindow *window, time_t now) {
  return window->used != USAGE_UNKNOWN && !usage_window_expired(window, now);
}

// Chaque texte expire au reset qu'il décrit : le menu n'affiche jamais un quota périmé.
static void prv_reload_glance(AppGlanceReloadSession *session, size_t limit, void *context) {
  const Usage *usage = context;
  time_t now = time(NULL);
  char text[40];

  if (usage->plan == PlanCredits && limit >= 1) {
    if (usage_window_expired(&usage->credits, now)) return;
    snprintf(text, sizeof(text), TR("%s left", "%s restants"), usage->balance);
    prv_add_slice(session, text, usage->credits.resets_at);
    return;
  }
  if (usage->plan != PlanQuotas) return;

  bool has_session = prv_is_current(&usage->session, now);
  bool has_weekly = prv_is_current(&usage->weekly, now);
  int session_percent = usage_percent(usage->session.used);
  int weekly_percent = usage_percent(usage->weekly.used);

  // Le premier texte non expiré est affiché : les deux quotas, puis celui qui reste.
  time_t shown_until = 0;
  if (has_session && has_weekly && limit >= 1) {
    time_t session_end = usage->session.resets_at, weekly_end = usage->weekly.resets_at;
    if (session_end && weekly_end) shown_until = session_end < weekly_end ? session_end : weekly_end;
    else shown_until = session_end ? session_end : weekly_end;
    snprintf(text, sizeof(text), TR("Sess. %d%% · week %d%%", "Sess. %d %% · sem. %d %%"), session_percent, weekly_percent);
    prv_add_slice(session, text, shown_until);
    limit--;
    if (!shown_until) return;
  }
  if (has_weekly && limit >= 1 && (!shown_until || usage->weekly.resets_at != shown_until)) {
    snprintf(text, sizeof(text), TR("Week %d%%", "Semaine %d %%"), weekly_percent);
    prv_add_slice(session, text, usage->weekly.resets_at);
  } else if (has_session && limit >= 1 && (!shown_until || usage->session.resets_at != shown_until)) {
    snprintf(text, sizeof(text), TR("Session %d%%", "Session %d %%"), session_percent);
    prv_add_slice(session, text, usage->session.resets_at);
  }
}

void usage_update_glance(const Usage *usage) {
  app_glance_reload(prv_reload_glance, (void *)usage);
}
