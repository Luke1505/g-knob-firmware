#include "ble_media.h"
#include <string.h>
#include "esp_check.h"
#include "esp_hidd.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

#define NAME      "G-Knob"
#define REPORT_ID 1
#define MIC_ID    2

static const char *TAG = "ble";
static esp_hidd_dev_t *hid;
static QueueHandle_t queue;
static volatile bool connected;
static ble_diag_t diag = { .mic_error = -1 };

void ble_store_config_init(void);

// Consumer Control: ein 16-Bit-Wert mit der gedrueckten Funktion, 0 = losgelassen.
static const uint8_t REPORT_MAP[] = {
    0x05, 0x0C,       // Usage Page (Consumer)
    0x09, 0x01,       // Usage (Consumer Control)
    0xA1, 0x01,       // Collection (Application)
    0x85, REPORT_ID,  //   Report ID
    0x15, 0x00,       //   Logical Minimum 0
    0x26, 0xFF, 0x03, //   Logical Maximum 1023
    0x19, 0x00,       //   Usage Minimum 0
    0x2A, 0xFF, 0x03, //   Usage Maximum 1023
    0x75, 0x10,       //   Report Size 16
    0x95, 0x01,       //   Report Count 1
    0x81, 0x00,       //   Input (Data, Array)
    0xC0,             // End Collection
    0x05, 0x0B,       // Usage Page (Telephony)
    0x09, 0x01,       // Usage (Phone)
    0xA1, 0x01,       // Collection (Application)
    0x85, MIC_ID,     //   Report ID
    0x09, 0x2F,       //   Usage (Phone Mute)
    0x15, 0x00,       //   Logical Minimum 0
    0x25, 0x01,       //   Logical Maximum 1
    0x75, 0x01,       //   Report Size 1
    0x95, 0x01,       //   Report Count 1
    0x81, 0x02,       //   Input (Data, Variable, Absolute)
    0x75, 0x07,       //   Report Size 7
    0x81, 0x03,       //   Input (Constant) als Fuellung
    0xC0,             // End Collection
};

static esp_hid_raw_report_map_t maps[] = { { .data = REPORT_MAP, .len = sizeof(REPORT_MAP) } };

static const esp_hid_device_config_t config = {
    .vendor_id = 0x16C0, .product_id = 0x05DF, .version = 0x0100,
    .device_name = NAME, .manufacturer_name = "Eigenbau", .serial_number = "1",
    .report_maps = maps, .report_maps_len = 1,
};

static int on_gap(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    static const ble_uuid16_t service = BLE_UUID16_INIT(0x1812); // HID
    struct ble_hs_adv_fields f = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .appearance = ESP_HID_APPEARANCE_KEYBOARD, .appearance_is_present = 1,
        .name = (const uint8_t *)NAME, .name_len = strlen(NAME), .name_is_complete = 1,
        .uuids16 = &service, .num_uuids16 = 1, .uuids16_is_complete = 1,
    };
    const struct ble_gap_adv_params p = { .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN };
    int rc = ble_gap_adv_set_fields(&f);
    if (rc == 0) rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) ESP_LOGW(TAG, "Werben fehlgeschlagen: %d", rc);
}

static int on_gap(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) advertise();
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        memset(diag.subs, 0, sizeof(diag.subs));
        // fall through
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE: { // welche Meldungen will der Rechner haben?
        int free_slot = -1, i;
        for (i = 0; i < BLE_DIAG_SUBS; i++) {
            if (diag.subs[i] == event->subscribe.attr_handle) break;
            if (!diag.subs[i] && free_slot < 0) free_slot = i;
        }
        if (i == BLE_DIAG_SUBS) i = free_slot;
        if (i >= 0) diag.subs[i] = event->subscribe.cur_notify ? event->subscribe.attr_handle : 0;
        break;
    }
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "Verschluesselung: %d", event->enc_change.status);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: { // Rechner hat die Kopplung geloescht: alte Bindung verwerfen
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default:
        break;
    }
    return 0;
}

static void on_hid(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == ESP_HIDD_START_EVENT) {
        advertise();
    } else if (id == ESP_HIDD_CONNECT_EVENT) {
        connected = true;
        ESP_LOGI(TAG, "verbunden");
    } else if (id == ESP_HIDD_DISCONNECT_EVENT) {
        connected = false;
        ESP_LOGI(TAG, "getrennt");
    }
}

static void sender(void *arg)
{
    uint16_t usage;
    for (;;) {
        if (xQueueReceive(queue, &usage, portMAX_DELAY) != pdTRUE || !connected) continue;
        bool mic = usage == MEDIA_MIC;
        uint8_t id = mic ? MIC_ID : REPORT_ID;
        size_t len = mic ? 1 : 2;
        uint8_t report[2] = { mic ? 1 : usage & 0xFF, mic ? 0 : usage >> 8 };
        esp_err_t err = esp_hidd_dev_input_set(hid, 0, id, report, len);
        ESP_LOGI(TAG, "medien 0x%02x: %s", usage, esp_err_to_name(err));
        if (mic) diag.mic_sent++, diag.mic_error = err;
        else diag.media_sent++;
        vTaskDelay(pdMS_TO_TICKS(30));
        memset(report, 0, sizeof(report));
        esp_hidd_dev_input_set(hid, 0, id, report, len);
        vTaskDelay(pdMS_TO_TICKS(15));
    }
}

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_media_diag(ble_diag_t *out)
{
    *out = diag;
}

bool ble_media_connected(void)
{
    return connected;
}

void ble_media_send(media_t usage)
{
    uint16_t u = usage;
    if (queue && connected && u != MEDIA_NONE) xQueueSend(queue, &u, 0);
}

esp_err_t ble_media_start(void)
{
    queue = xQueueCreate(16, sizeof(uint16_t));
    ESP_RETURN_ON_FALSE(queue, ESP_ERR_NO_MEM, TAG, "Warteschlange");
    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "NimBLE");

    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO; // koppeln ohne Zahlencode
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ID | BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ID | BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    ESP_RETURN_ON_ERROR(esp_hidd_dev_init(&config, ESP_HID_TRANSPORT_BLE, on_hid, &hid), TAG, "HID");
    ble_svc_gap_device_name_set(NAME);
    ble_store_config_init();
    ESP_RETURN_ON_FALSE(xTaskCreate(sender, "ble_send", 3072, NULL, 5, NULL) == pdPASS, ESP_ERR_NO_MEM, TAG, "Task");
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
