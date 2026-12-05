// Reine Logik: Gruppen (Favoriten, Raeume, Arten) und Favoritenliste.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "ha_model.h"

#define HA_GROUPS_MAX 32
#define HA_FAV_LEN    640 // durch Leerzeichen getrennte IDs

typedef enum { HA_GROUP_FAVORITES, HA_GROUP_ROOM, HA_GROUP_KIND, HA_GROUP_ALL } ha_group_type_t;

typedef struct {
    ha_group_type_t type;
    ha_kind_t kind;
    char name[HA_ROOM_LEN];
    int count;
} ha_group_t;

int ha_groups(const ha_model_t *m, const char *favorites, ha_group_t out[HA_GROUPS_MAX]);
int ha_members(const ha_model_t *m, const char *favorites, const ha_group_t *g, int out[HA_MAX]);
bool ha_fav_has(const char *favorites, const char *id);
// Fuegt hinzu oder entfernt; liefert, ob die ID danach Favorit ist.
bool ha_fav_toggle(char *favorites, size_t len, const char *id);
