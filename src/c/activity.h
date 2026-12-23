#pragma once
#include <pebble.h>

// Mêmes valeurs que RECENT_DAYS, MODEL_ROWS et NAME_SIZE dans src/pkjs/activity.js.
#define ACTIVITY_DAYS 8
#define ACTIVITY_MODELS 5
#define ACTIVITY_NAME_SIZE 28

// Reçu tel quel du téléphone (encodeRows dans src/pkjs/activity.js). Ligne inutilisée : 0 requête.
// Nom vide : les autres modèles, réunis.
typedef struct {
  char name[ACTIVITY_NAME_SIZE];
  uint32_t requests;
  uint32_t share;  // part du total de la période, en dix-millièmes
} ModelShare;

typedef struct {
  int32_t account;
  int32_t fetched_at;  // 0 : aucune mesure
  int32_t weekday;     // jour UTC de la dernière barre, 0 : dimanche
  int32_t total;       // requêtes sur 30 jours
  int32_t has_models;
  uint32_t days[ACTIVITY_DAYS];  // du plus ancien au jour en cours
} ActivitySummary;

// Dernière mesure réussie, conservée sur la montre pour l'affichage hors ligne.
typedef struct {
  ActivitySummary summary;
  ModelShare recent[ACTIVITY_MODELS];  // sur les `ACTIVITY_DAYS` derniers jours
  ModelShare month[ACTIVITY_MODELS];   // sur 30 jours
} Activity;

void activity_load(Activity *activity);
void activity_clear(Activity *activity);

// Lit et conserve un message de l'iPhone. Renvoie false, sans rien changer, s'il est incomplet.
bool activity_read(Activity *activity, DictionaryIterator *message);

void activity_draw_days(GContext *ctx, GRect bounds, const Activity *activity);
void activity_draw_models(GContext *ctx, GRect bounds, const Activity *activity, bool month);
