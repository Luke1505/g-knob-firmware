#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ha_model.h"

static void apply(ha_model_t *m, const char *json)
{
    cJSON *j = cJSON_Parse(json);
    assert(j);
    ha_apply_event(m, j);
    cJSON_Delete(j);
}

static void expect(char *cmd, const char *part)
{
    assert(cmd);
    if (!strstr(cmd, part)) { printf("fehlt %s in %s\n", part, cmd); assert(0); }
    free(cmd);
}

int main(void)
{
    ha_model_t m;
    assert(ha_parse_entities("light.wohnzimmer, cover.bad\nclimate.flur\r\n", &m) == 3);
    assert(!strcmp(m.e[1].id, "cover.bad"));
    assert(ha_parse_entities("", &m) == 0);
    assert(ha_parse_entities("Light.X", &m) == -1);
    assert(ha_parse_entities("light.<script>", &m) == -1);
    assert(ha_parse_entities("ohnepunkt", &m) == -1);
    char many[(HA_MAX + 2) * 12] = "";
    for (int i = 0; i <= HA_MAX; i++) sprintf(many + strlen(many), "light.x%d ", i);
    assert(ha_parse_entities(many, &m) == -1); // mehr als HA_MAX von Hand: Fehler

    // automatische Suche: "id|Raum;" je Geraet, nimmt die ersten HA_MAX, ueberspringt Unbrauchbares
    char found[(HA_MAX + 2) * 16] = "";
    for (int i = 0; i <= HA_MAX; i++) sprintf(found + strlen(found), "light.x%d|;", i);
    ha_apply_discovery(&m, found);
    assert(m.count == HA_MAX && !strcmp(m.e[0].id, "light.x0") && !strcmp(m.e[0].room, ""));
    ha_apply_discovery(&m, " light.a|K\xc3\xbc" "che; Kaputt.X|x;ohnepunkt|y;\n cover.b|Bad ;switch.c;");
    assert(m.count == 3 && !strcmp(m.e[0].room, "K\xc3\xbc" "che") && !strcmp(m.e[1].room, "Bad") && !strcmp(m.e[2].room, ""));
    assert(!strcmp(m.e[1].id, "cover.b") && !strcmp(m.e[1].state, "?"));
    ha_apply_discovery(&m, "");
    assert(m.count == 0);
    // laufender Titel aus Home Assistant (z. B. Spotify): spielend vor pausiert, ohne Titel nichts
    ha_apply_discovery(&m, "media_player.tv|;media_player.spotify|;light.a|;");
    assert(ha_now_playing(&m) == -1);
    apply(&m, "{\"a\":{\"media_player.tv\":{\"s\":\"paused\",\"a\":{\"media_title\":\"Film\"}},"
              "\"media_player.spotify\":{\"s\":\"playing\",\"a\":{\"media_title\":\"Lied\",\"media_artist\":\"B\xc3\xa4nd\",\"volume_level\":0.4}}}}");
    assert(ha_now_playing(&m) == 1 && !strcmp(m.e[1].media_title, "Lied") && !strcmp(m.e[1].media_artist, "B\xc3\xa4nd"));
    apply(&m, "{\"c\":{\"media_player.spotify\":{\"+\":{\"s\":\"idle\"},\"-\":{\"a\":[\"media_title\",\"media_artist\"]}}}}");
    assert(!m.e[1].media_title[0] && ha_now_playing(&m) == 0);

    char weather[48];
    assert(!ha_weather_text(&m, weather, sizeof weather) && !weather[0]);
    ha_apply_discovery(&m, "weather.zuhause|;light.a|;");
    assert(!ha_weather_text(&m, weather, sizeof weather));   // noch keine Werte
    apply(&m, "{\"a\":{\"weather.zuhause\":{\"s\":\"rainy\",\"a\":{\"temperature\":7.4}}}}");
    assert(ha_weather_text(&m, weather, sizeof weather) && !strcmp(weather, "7\xc2\xb0 Regen"));

    expect(ha_cmd_discover(7), "\"type\":\"render_template\"");
    expect(ha_cmd_unsubscribe(7, 8), "\"subscription\":7");

    assert(ha_valid_url("https://ha.example.org"));
    assert(ha_valid_url("https://ha.example.org:8123/"));
    assert(!ha_valid_url("http://ha.example.org"));       // Token nie unverschluesselt
    assert(!ha_valid_url("https://ha.example.org/pfad"));
    assert(!ha_valid_url("https://a\"b"));
    assert(!ha_valid_url("https://"));
    char ws[160];
    assert(ha_ws_url("https://ha.example.org/", ws, sizeof ws) && !strcmp(ws, "wss://ha.example.org/api/websocket"));
    assert(ha_valid_token("abcdefghij.ABCDEFGHIJ_-0123456789"));
    assert(!ha_valid_token("kurz"));
    assert(!ha_valid_token("abcdefghij abcdefghij abcdefghij"));

    ha_parse_entities("light.a cover.b climate.c switch.d media_player.e", &m);
    apply(&m, "{\"a\":{\"light.a\":{\"s\":\"on\",\"a\":{\"friendly_name\":\"K\\u00fcche gro\\u00df\",\"brightness\":128}},"
              "\"cover.b\":{\"s\":\"open\",\"a\":{\"current_position\":70}},"
              "\"climate.c\":{\"s\":\"heat\",\"a\":{\"temperature\":21.5}},"
              "\"switch.d\":{\"s\":\"off\",\"a\":{}},"
              "\"light.fremd\":{\"s\":\"on\",\"a\":{}}}}");
    assert(!strcmp(m.e[0].name, "K\xc3\xbc" "che gro\xc3\x9f") && m.e[0].has_value && (int)m.e[0].value == 50);
    assert((int)m.e[1].value == 70 && m.e[2].value == 21.5f && !m.e[3].has_value);
    apply(&m, "{\"c\":{\"light.a\":{\"+\":{\"s\":\"off\"},\"-\":{\"a\":[\"brightness\"]}}}}");
    assert(!strcmp(m.e[0].state, "off") && m.e[0].has_value && m.e[0].value == 0);
    apply(&m, "{\"c\":{\"cover.b\":{\"+\":{\"a\":{\"current_position\":20}}}}}");
    assert((int)m.e[1].value == 20 && !strcmp(m.e[1].state, "open"));
    apply(&m, "{\"r\":[\"switch.d\"]}");
    assert(!strcmp(m.e[3].state, "entfernt"));

    assert(ha_step(&m.e[0], 0, 3) == 15);
    assert(ha_step(&m.e[0], 98, 3) == 100);
    assert(ha_step(&m.e[2], 21.5f, -2) == 20.5f);
    assert(ha_step(&m.e[2], 30, 5) == 30);

    // Namen werden nie mitten in einem Zeichen abgeschnitten
    char cut[4];
    ha_copy_text("a\xc3\xa4\xc3\xb6", cut, sizeof cut);
    assert(!strcmp(cut, "a\xc3\xa4"));
    ha_copy_text("ab\xc3\xa4", cut, sizeof cut);
    assert(!strcmp(cut, "ab"));
    assert(!strcmp(ha_state_de("off"), "aus") && !strcmp(ha_state_de("opening"), "\xc3\xb6" "ffnet"));
    assert(!strcmp(ha_state_de("sonstwas"), "sonstwas"));

    expect(ha_cmd_subscribe(&m, 1), "\"type\":\"subscribe_entities\"");
    expect(ha_cmd_toggle(&m.e[0], 2), "\"domain\":\"light\",\"service\":\"toggle\"");
    expect(ha_cmd_set(&m.e[0], 40, 3), "\"brightness_pct\":40");
    expect(ha_cmd_set(&m.e[1], 30, 4), "\"service\":\"set_cover_position\"");
    expect(ha_cmd_set(&m.e[2], 19.5f, 5), "\"temperature\":19.5");
    expect(ha_cmd_set(&m.e[4], 30, 6), "\"volume_level\":0.3");
    assert(ha_cmd_set(&m.e[3], 30, 7) == NULL);           // Schalter hat keinen Wert
    puts("OK");
    return 0;
}
