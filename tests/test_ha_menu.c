#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ha_menu.h"

int main(void)
{
    ha_model_t m;
    ha_apply_discovery(&m, "light.a|Zimmer;light.b|Bad;cover.c|Bad;switch.d|;scene.e|");
    ha_group_t g[HA_GROUPS_MAX];
    int idx[HA_MAX];

    // ohne Favoriten: Raeume alphabetisch, dann vorhandene Arten, dann alle
    int n = ha_groups(&m, "", g);
    assert(n == 7);
    assert(!strcmp(g[0].name, "Bad") && g[0].count == 2 && !strcmp(g[1].name, "Zimmer"));
    assert(!strcmp(g[2].name, "Lichter") && g[2].count == 2);
    assert(!strcmp(g[n - 1].name, "Alle Ger\xc3\xa4te") && g[n - 1].count == 5);
    assert(ha_members(&m, "", &g[0], idx) == 2 && idx[0] == 1 && idx[1] == 2);

    // Favoriten kommen zuerst, in der gespeicherten Reihenfolge
    char fav[64] = "";
    assert(ha_fav_toggle(fav, sizeof fav, "cover.c"));
    assert(ha_fav_toggle(fav, sizeof fav, "light.a"));
    assert(ha_fav_has(fav, "light.a") && !ha_fav_has(fav, "light.")); // nur ganze IDs
    n = ha_groups(&m, fav, g);
    assert(!strcmp(g[0].name, "Favoriten") && g[0].count == 2);
    assert(ha_members(&m, fav, &g[0], idx) == 2 && idx[0] == 2 && idx[1] == 0);
    assert(!ha_fav_toggle(fav, sizeof fav, "cover.c") && !strcmp(fav, "light.a"));

    // voller Speicher: nichts abschneiden
    char tiny[10] = "light.a";
    assert(!ha_fav_toggle(tiny, sizeof tiny, "light.b") && !strcmp(tiny, "light.a"));

    // Favorit, der nicht mehr existiert, erzeugt keine leere Gruppe
    n = ha_groups(&m, "light.weg", g);
    assert(strcmp(g[0].name, "Favoriten") != 0);
    // Wetter ist keine Bedienung: nie in Gruppen
    ha_apply_discovery(&m, "weather.x|Bad;light.a|Bad;");
    n = ha_groups(&m, "weather.x", g);
    for (int i = 0; i < n; i++) assert(ha_members(&m, "weather.x", &g[i], idx) == (g[i].type == HA_GROUP_FAVORITES ? 0 : 1));
    ha_apply_discovery(&m, "");
    assert(ha_groups(&m, "", g) == 0);
    puts("OK");
    return 0;
}
