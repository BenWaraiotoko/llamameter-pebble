#pragma once
#include <pebble.h>

// Mêmes valeurs que STATUS dans src/pkjs/usage.js.
typedef enum {
  StatusOk = 0,
  StatusNoKey = 1,
  StatusUnauthorized = 2,
  StatusOffline = 3,
  StatusRateLimited = 4,
  StatusHttp = 5,
  StatusFormat = 6,
  // Propre à la montre : l'app Pebble de l'iPhone ne répond pas.
  StatusPhoneUnreachable = 7,
} UsageStatus;

// Mêmes valeurs que PLAN dans src/pkjs/usage.js.
typedef enum {
  PlanNone = 0,
  PlanQuotas = 1,
  PlanCredits = 2,
} UsagePlan;

#define USAGE_FULL 10000
#define USAGE_UNKNOWN (-1)

// Part utilisée en dix-millièmes, ou USAGE_UNKNOWN. `resets_at` : 0 si l'API ne le donne pas.
typedef struct {
  int32_t used;
  int32_t resets_at;
} UsageWindow;

// Dernière mesure réussie, conservée sur la montre pour l'affichage hors ligne.
typedef struct {
  int32_t plan;
  int32_t account;
  int32_t fetched_at;
  UsageWindow session;
  UsageWindow weekly;
  UsageWindow credits;
  char balance[16];
  char allowance[16];
  char purchased[16];
} Usage;

bool usage_load(Usage *usage);
void usage_save(const Usage *usage);
void usage_delete(void);

// La période mesurée est terminée : la valeur ne veut plus rien dire.
bool usage_window_expired(const UsageWindow *window, time_t now);
int usage_percent(int32_t used);
GColor usage_color(int32_t used);

// « 15:00 » aujourd'hui, « lun. 02:00 » à moins de 6 jours, « 15 oct. » au-delà.
// En anglais : « 3:00 PM » ou « 15:00 » selon la montre, « Mon 02:00 », « Oct 15 ».
void usage_format_time(char *buffer, size_t size, time_t time, time_t now);

// Sous-titre de l'app dans le menu de la montre.
void usage_update_glance(const Usage *usage);
