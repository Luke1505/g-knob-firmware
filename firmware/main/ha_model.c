#include "ha_model.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool id_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
}

int ha_parse_entities(const char *text, ha_model_t *m)
{
    memset(m, 0, sizeof(*m));
    const char *p = text;
    while (*p) {
        if (strchr(", \t\r\n", *p)) { p++; continue; }
        size_t n = 0;
        int dots = 0;
        while (p[n] && !strchr(", \t\r\n", p[n])) {
            if (!id_char(p[n])) return -1;
            dots += p[n] == '.';
            n++;
        }
        if (dots != 1 || p[0] == '.' || p[n - 1] == '.' || n >= HA_ID_LEN || m->count == HA_MAX) return -1;
        ha_entity_t *e = &m->e[m->count++];
        memcpy(e->id, p, n);
        snprintf(e->name, sizeof(e->name), "%.*s", (int)n, p);
        strcpy(e->state, "?");
        p += n;
    }
    return m->count;
}

void ha_apply_discovery(ha_model_t *m, const char *list)
{
    static const char *space = " \t\r\n";
    memset(m, 0, sizeof(*m));
    while (*list && m->count < HA_MAX) {
        size_t item = strcspn(list, ";");
        const char *p = list + strspn(list, space);
        size_t left = (list + item) > p ? (size_t)(list + item - p) : 0;
        size_t id_len = strcspn(p, "|; \t\r\n");
        if (id_len > left) id_len = left;
        int dots = 0;
        bool ok = id_len > 0 && id_len < HA_ID_LEN && p[0] != '.' && p[id_len - 1] != '.';
        for (size_t i = 0; ok && i < id_len; i++) {
            ok = id_char(p[i]);
            dots += p[i] == '.';
        }
        if (ok && dots == 1) {
            ha_entity_t *e = &m->e[m->count++];
            memcpy(e->id, p, id_len);
            ha_copy_text(e->id, e->name, sizeof(e->name));
            strcpy(e->state, "?");
            const char *room = memchr(p, '|', left);
            if (room) {
                char tmp[96];
                size_t n = list + item - (room + 1);
                if (n >= sizeof(tmp)) n = sizeof(tmp) - 1;
                memcpy(tmp, room + 1, n);
                while (n && strchr(space, tmp[n - 1])) n--;
                tmp[n] = '\0';
                ha_copy_text(tmp, e->room, sizeof(e->room));
            }
        }
        list += item;
        if (*list == ';') list++;
    }
}

bool ha_valid_url(const char *url)
{
    if (strncmp(url, "https://", 8) != 0) return false;
    const char *h = url + 8;
    size_t n = 0;
    while (h[n] && (isalnum((unsigned char)h[n]) || strchr(".-:", h[n]))) n++;
    return n > 0 && n < 100 && (h[n] == '\0' || strcmp(h + n, "/") == 0);
}

bool ha_ws_url(const char *url, char *out, size_t len)
{
    if (!ha_valid_url(url)) return false;
    const char *h = url + 8;
    int w = snprintf(out, len, "wss://%.*s/api/websocket", (int)strcspn(h, "/"), h);
    return w > 0 && (size_t)w < len;
}

bool ha_valid_token(const char *token)
{
    size_t n = 0;
    for (; token[n]; n++) {
        if (!isalnum((unsigned char)token[n]) && !strchr("._-", token[n])) return false;
    }
    return n >= 20 && n <= HA_TOKEN_MAX;
}

ha_kind_t ha_kind(const char *id)
{
    static const struct { const char *prefix; ha_kind_t kind; } map[] = {
        { "light.", HA_LIGHT }, { "cover.", HA_COVER }, { "climate.", HA_CLIMATE },
        { "media_player.", HA_MEDIA }, { "fan.", HA_FAN }, { "weather.", HA_WEATHER }, { "scene.", HA_SCENE }, { "script.", HA_SCENE },
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strncmp(id, map[i].prefix, strlen(map[i].prefix)) == 0) return map[i].kind;
    }
    return HA_OTHER;
}

void ha_copy_text(const char *utf8, char *out, size_t len)
{
    size_t n = strlen(utf8);
    if (n >= len) {
        n = len - 1;
        while (n > 0 && ((unsigned char)utf8[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, utf8, n);
    out[n] = '\0';
}

const char *ha_state_de(const char *state)
{
    static const char *map[][2] = {
        { "on", "an" }, { "off", "aus" }, { "open", "offen" }, { "closed", "zu" }, { "opening", "öffnet" },
        { "closing", "schließt" }, { "heat", "heizt" }, { "cool", "kühlt" }, { "auto", "automatisch" },
        { "playing", "läuft" }, { "paused", "pausiert" }, { "idle", "bereit" }, { "unavailable", "nicht erreichbar" },
        { "unknown", "unbekannt" },
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strcmp(state, map[i][0]) == 0) return map[i][1];
    }
    return state;
}

static ha_entity_t *find(ha_model_t *m, const char *id)
{
    for (int i = 0; i < m->count; i++) {
        if (strcmp(m->e[i].id, id) == 0) return &m->e[i];
    }
    return NULL;
}

static const char *value_attr(ha_kind_t k)
{
    switch (k) {
    case HA_LIGHT:   return "brightness";
    case HA_COVER:   return "current_position";
    case HA_CLIMATE: return "temperature";
    case HA_WEATHER: return "temperature";
    case HA_MEDIA:   return "volume_level";
    case HA_FAN:     return "percentage";
    default:         return NULL;
    }
}

static void apply_entry(ha_entity_t *e, const cJSON *add)
{
    const cJSON *s = cJSON_GetObjectItem(add, "s");
    if (cJSON_IsString(s)) snprintf(e->state, sizeof(e->state), "%s", s->valuestring);
    const cJSON *a = cJSON_GetObjectItem(add, "a");
    const cJSON *name = cJSON_GetObjectItem(a, "friendly_name");
    if (cJSON_IsString(name)) ha_copy_text(name->valuestring, e->name, sizeof(e->name));
    ha_kind_t k = ha_kind(e->id);
    if (k == HA_MEDIA) {
        const cJSON *t = cJSON_GetObjectItem(a, "media_title"), *by = cJSON_GetObjectItem(a, "media_artist");
        if (cJSON_IsString(t)) ha_copy_text(t->valuestring, e->media_title, sizeof(e->media_title));
        if (cJSON_IsString(by)) ha_copy_text(by->valuestring, e->media_artist, sizeof(e->media_artist));
    }
    const char *attr = value_attr(k);
    const cJSON *v = attr ? cJSON_GetObjectItem(a, attr) : NULL;
    if (cJSON_IsNumber(v)) {
        float x = (float)v->valuedouble;
        if (k == HA_LIGHT) x = roundf(x * 100.0f / 255.0f);
        if (k == HA_MEDIA) x = roundf(x * 100.0f);
        e->value = x;
        e->has_value = true;
    }
    // ausgeschaltetes Licht: Drehen soll es mit der gewaehlten Helligkeit einschalten
    if (k == HA_LIGHT && strcmp(e->state, "off") == 0) {
        e->value = 0;
        e->has_value = true;
    }
}

void ha_apply_event(ha_model_t *m, const cJSON *event)
{
    const cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(event, "a")) {
        ha_entity_t *e = item->string ? find(m, item->string) : NULL;
        if (e) {
            e->has_value = false;
            e->media_title[0] = e->media_artist[0] = '\0';
            apply_entry(e, item);
        }
    }
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(event, "c")) {
        ha_entity_t *e = item->string ? find(m, item->string) : NULL;
        if (!e) continue;
        const cJSON *gone, *removed = cJSON_GetObjectItem(cJSON_GetObjectItem(item, "-"), "a");
        const char *attr = value_attr(ha_kind(e->id));
        cJSON_ArrayForEach(gone, removed) {
            if (!cJSON_IsString(gone)) continue;
            if (attr && strcmp(gone->valuestring, attr) == 0) e->has_value = false;
            if (strcmp(gone->valuestring, "media_title") == 0) e->media_title[0] = '\0';
            if (strcmp(gone->valuestring, "media_artist") == 0) e->media_artist[0] = '\0';
        }
        apply_entry(e, cJSON_GetObjectItem(item, "+"));
    }
    cJSON_ArrayForEach(item, cJSON_GetObjectItem(event, "r")) {
        ha_entity_t *e = cJSON_IsString(item) ? find(m, item->valuestring) : NULL;
        if (e) {
            strcpy(e->state, "entfernt");
            e->has_value = false;
        }
    }
}

bool ha_weather_text(const ha_model_t *m, char *out, size_t len)
{
    static const char *map[][2] = {
        { "sunny", "sonnig" }, { "clear-night", "klar" }, { "partlycloudy", "heiter" }, { "cloudy", "bewölkt" },
        { "rainy", "Regen" }, { "pouring", "Starkregen" }, { "snowy", "Schnee" }, { "snowy-rainy", "Schneeregen" },
        { "fog", "Nebel" }, { "windy", "windig" }, { "windy-variant", "windig" }, { "hail", "Hagel" },
        { "lightning", "Gewitter" }, { "lightning-rainy", "Gewitter" }, { "exceptional", "Unwetter" },
    };
    out[0] = '\0';
    for (int i = 0; i < m->count; i++) {
        const ha_entity_t *e = &m->e[i];
        if (ha_kind(e->id) != HA_WEATHER || !e->has_value) continue;
        const char *text = "";
        for (size_t k = 0; k < sizeof(map) / sizeof(map[0]); k++) {
            if (strcmp(e->state, map[k][0]) == 0) text = map[k][1];
        }
        snprintf(out, len, "%d° %s", (int)lroundf(e->value), text);
        return true;
    }
    return false;
}

int ha_now_playing(const ha_model_t *m)
{
    int paused = -1;
    for (int i = 0; i < m->count; i++) {
        const ha_entity_t *e = &m->e[i];
        if (ha_kind(e->id) != HA_MEDIA || !e->media_title[0]) continue;
        if (strcmp(e->state, "playing") == 0) return i;
        if (paused < 0 && strcmp(e->state, "paused") == 0) paused = i;
    }
    return paused;
}

float ha_step(const ha_entity_t *e, float value, int detents)
{
    ha_kind_t k = ha_kind(e->id);
    float step = k == HA_CLIMATE ? 0.5f : k == HA_MEDIA ? 2 : k == HA_FAN ? 10 : 5;
    float lo = k == HA_CLIMATE ? 5 : 0, hi = k == HA_CLIMATE ? 30 : 100;
    value += step * (float)detents;
    return value < lo ? lo : value > hi ? hi : value;
}

static char *finish(cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    return s;
}

// Nur steuerbare Geraete; Schalter zuletzt, davon gibt es meist sehr viele.
static const char DISCOVER[] =
    "{% set l = (states.weather|list)[:1] + (states.light|list) + (states.cover|list) + (states.climate|list) + (states.media_player|list)"
    " + (states.fan|list) + (states.scene|list) + (states.switch|list) %}"
    "{% for s in (l|rejectattr('state','eq','unavailable')|list)[:60] %}{{ s.entity_id }}|{{ area_name(s.entity_id) or '' }};{% endfor %}";

char *ha_cmd_discover(int id)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", id);
    cJSON_AddStringToObject(j, "type", "render_template");
    cJSON_AddStringToObject(j, "template", DISCOVER);
    return finish(j);
}

char *ha_cmd_unsubscribe(int subscription, int id)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", id);
    cJSON_AddStringToObject(j, "type", "unsubscribe_events");
    cJSON_AddNumberToObject(j, "subscription", subscription);
    return finish(j);
}

char *ha_cmd_subscribe(const ha_model_t *m, int id)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", id);
    cJSON_AddStringToObject(j, "type", "subscribe_entities");
    cJSON *list = cJSON_AddArrayToObject(j, "entity_ids");
    for (int i = 0; i < m->count; i++) cJSON_AddItemToArray(list, cJSON_CreateString(m->e[i].id));
    return finish(j);
}

static cJSON *call(const ha_entity_t *e, const char *service, int id)
{
    char domain[24];
    snprintf(domain, sizeof(domain), "%.*s", (int)strcspn(e->id, "."), e->id);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", id);
    cJSON_AddStringToObject(j, "type", "call_service");
    cJSON_AddStringToObject(j, "domain", domain);
    cJSON_AddStringToObject(j, "service", service);
    cJSON_AddStringToObject(cJSON_AddObjectToObject(j, "target"), "entity_id", e->id);
    return j;
}

char *ha_cmd_toggle(const ha_entity_t *e, int id)
{
    ha_kind_t k = ha_kind(e->id);
    return finish(call(e, k == HA_SCENE ? "turn_on" : k == HA_MEDIA ? "media_play_pause" : "toggle", id));
}

char *ha_cmd_set(const ha_entity_t *e, float value, int id)
{
    const char *service, *key;
    double v = value;
    switch (ha_kind(e->id)) {
    case HA_LIGHT:   service = "turn_on";            key = "brightness_pct"; break;
    case HA_COVER:   service = "set_cover_position"; key = "position";       break;
    case HA_CLIMATE: service = "set_temperature";    key = "temperature";    break;
    case HA_MEDIA:   service = "volume_set";         key = "volume_level";   v = round(v) / 100.0; break;
    case HA_FAN:     service = "set_percentage";     key = "percentage";     break;
    default:         return NULL;
    }
    cJSON *j = call(e, service, id);
    cJSON_AddNumberToObject(cJSON_AddObjectToObject(j, "service_data"), key, v);
    return finish(j);
}
