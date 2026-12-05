#include "ha_menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *find_fav(const char *favorites, const char *id)
{
    size_t n = strlen(id);
    for (const char *p = favorites; (p = strstr(p, id)) != NULL; p += n) {
        if ((p == favorites || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0')) return p;
    }
    return NULL;
}

bool ha_fav_has(const char *favorites, const char *id)
{
    return id[0] && find_fav(favorites, id);
}

bool ha_fav_toggle(char *favorites, size_t len, const char *id)
{
    const char *hit = id[0] ? find_fav(favorites, id) : NULL;
    if (hit) {
        size_t at = hit - favorites, end = at + strlen(id);
        if (favorites[end] == ' ') end++;
        else if (at > 0) at--;
        memmove(favorites + at, favorites + end, strlen(favorites + end) + 1);
        return false;
    }
    size_t have = strlen(favorites);
    if (!id[0] || have + (have ? 1 : 0) + strlen(id) + 1 > len) return false;
    snprintf(favorites + have, len - have, "%s%s", have ? " " : "", id);
    return true;
}

int ha_members(const ha_model_t *m, const char *favorites, const ha_group_t *g, int out[HA_MAX])
{
    int n = 0;
    // Wetter wird nur angezeigt, nicht bedient
    if (g->type == HA_GROUP_FAVORITES) { // Reihenfolge wie gespeichert
        const char *p = favorites;
        while (*p && n < HA_MAX) {
            size_t len = strcspn(p, " ");
            for (int i = 0; i < m->count; i++) {
                if (ha_kind(m->e[i].id) != HA_WEATHER && strlen(m->e[i].id) == len && strncmp(m->e[i].id, p, len) == 0) {
                    out[n++] = i;
                    break;
                }
            }
            p += len;
            p += strspn(p, " ");
        }
        return n;
    }
    for (int i = 0; i < m->count; i++) {
        if (ha_kind(m->e[i].id) == HA_WEATHER) continue;
        if (g->type == HA_GROUP_ALL || (g->type == HA_GROUP_ROOM && strcmp(m->e[i].room, g->name) == 0) ||
            (g->type == HA_GROUP_KIND && ha_kind(m->e[i].id) == g->kind)) {
            out[n++] = i;
        }
    }
    return n;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(((const ha_group_t *)a)->name, ((const ha_group_t *)b)->name);
}

static void add(const ha_model_t *m, const char *favorites, ha_group_t *out, int *n, ha_group_type_t type,
                ha_kind_t kind, const char *name)
{
    if (*n >= HA_GROUPS_MAX) return;
    ha_group_t g = { .type = type, .kind = kind };
    snprintf(g.name, sizeof(g.name), "%s", name);
    int idx[HA_MAX];
    g.count = ha_members(m, favorites, &g, idx);
    if (g.count) out[(*n)++] = g;
}

int ha_groups(const ha_model_t *m, const char *favorites, ha_group_t out[HA_GROUPS_MAX])
{
    static const char *kinds[] = {
        [HA_LIGHT] = "Lichter", [HA_COVER] = "Rollläden", [HA_CLIMATE] = "Klima", [HA_MEDIA] = "Medien",
        [HA_FAN] = "Lüfter", [HA_SCENE] = "Szenen", [HA_OTHER] = "Schalter & mehr",
    };
    int n = 0;
    add(m, favorites, out, &n, HA_GROUP_FAVORITES, HA_OTHER, "Favoriten");
    int first_room = n;
    for (int i = 0; i < m->count; i++) {
        if (!m->e[i].room[0]) continue;
        bool seen = false;
        for (int j = first_room; j < n; j++) seen = seen || strcmp(out[j].name, m->e[i].room) == 0;
        if (!seen && n < HA_GROUPS_MAX - 8) add(m, favorites, out, &n, HA_GROUP_ROOM, HA_OTHER, m->e[i].room);
    }
    qsort(out + first_room, n - first_room, sizeof(out[0]), by_name);
    for (int k = HA_LIGHT; k <= HA_OTHER; k++) add(m, favorites, out, &n, HA_GROUP_KIND, (ha_kind_t)k, kinds[k]);
    add(m, favorites, out, &n, HA_GROUP_ALL, HA_OTHER, "Alle Geräte");
    return n;
}
