#include "mqtt_link.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "perf.h"
#include "sdkconfig.h"
#include "sensor_state.h"
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#define MQTT_LINK_TOPIC "esp32-sensor-node/sensor"
#define MQTT_LINK_QOS 0 /* fire-and-forget: a lost reading is replaced one second later */

/*
 * TLS files, embedded by EMBED_TXTFILES in main/CMakeLists.txt.
 * The build adds a null terminator, so the client finds the length itself.
 *   ca.crt:                the project CA. The client uses it to check the broker certificate.
 *   esp32-sensor-node.crt: the client certificate. Its CN is the MQTT user name on the broker.
 *   esp32-sensor-node.key: the private key of the client certificate.
 */
extern const char ca_crt_start[] asm("_binary_ca_crt_start");
extern const char client_crt_start[] asm("_binary_esp32_sensor_node_crt_start");
extern const char client_key_start[] asm("_binary_esp32_sensor_node_key_start");

static const char *TAG = "mqtt_link";
static esp_mqtt_client_handle_t s_mqtt_client;
static bool s_mqtt_connected;
static perf_stats_t s_publish_stats = {.name = "mqtt_publish"};

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data);

static void start_mqtt_client(void)
{
    /* Mutual TLS: the client checks the broker certificate against the
       project CA, and the broker checks the client certificate. The broker
       certificate has the broker IP address as a subjectAltName, so the
       host name check passes for an mqtts://<ip>:8883 URL. */
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = CONFIG_MQTT_BROKER_URL,
        .broker.verification.certificate = ca_crt_start,
        .credentials.authentication.certificate = client_crt_start,
        .credentials.authentication.key = client_key_start,
    };
    s_mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(s_mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_mqtt_client);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)handler_args;
    (void)base;
    (void)event_data;
    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT connected to broker");
        s_mqtt_connected = true;
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT disconnected");
        s_mqtt_connected = false;
        break;
    default:
        break; /* esp_mqtt_client handles its own reconnection; nothing else to react to yet */
    }
}

static void wifi_event_handler(void *handler_args, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)handler_args;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        /* Retry indefinitely rather than giving up after N attempts -- this
           is a fixed sensor node, not a battery-powered device, so always
           retrying is preferable to silently staying offline forever. */
        ESP_LOGW(TAG, "WiFi disconnected, retrying");
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "WiFi connected, got IP:" IPSTR, IP2STR(&event->ip_info.ip));
        if (s_mqtt_client == NULL) {
            start_mqtt_client();
        }
    }
}

void mqtt_link_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t wifi_init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = CONFIG_MQTT_WIFI_SSID,
            .password = CONFIG_MQTT_WIFI_PASSWORD,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* Non-blocking: WiFi/MQTT connect in the background via the event
       handlers above. mqtt_link_handler() just stays a no-op (guarded by
       s_mqtt_connected) until MQTT_EVENT_CONNECTED fires. */
    ESP_LOGI(TAG, "WiFi connect started (SSID: %s)", CONFIG_MQTT_WIFI_SSID);
}

void mqtt_link_handler(void)
{
    if (!s_mqtt_connected) {
        return;
    }

    sensor_reading_t reading;
    if (!sensor_state_get(&reading)) {
        return; /* no sensor reading yet */
    }

    char payload[96];
    int len;
    if (isnan(reading.humidity_percent)) {
        len = snprintf(payload, sizeof(payload), "{\"temperature_c\":%.2f}", reading.temperature_c);
    } else {
        len = snprintf(payload, sizeof(payload), "{\"temperature_c\":%.2f,\"humidity_percent\":%.2f}",
                        reading.temperature_c, reading.humidity_percent);
    }

    /* Measures the local esp_mqtt_client_publish() call itself (handing the
       message to the client's internal queue/task), not round-trip
       delivery to the broker -- esp-mqtt is asynchronous, especially at
       QoS 0, so there's no ack to time this against from here. */
    perf_timer_t publish_timer;
    perf_timer_start(&publish_timer);
    int msg_id = esp_mqtt_client_publish(s_mqtt_client, MQTT_LINK_TOPIC, payload, len, MQTT_LINK_QOS, 0);
    perf_sample_t publish_sample = perf_timer_stop(&publish_timer);
    ESP_LOGI(TAG, "MQTT publish call took %lld us, %" PRIu32 " cycles%s", publish_sample.us, publish_sample.cycles,
             publish_sample.cycles_valid ? "" : " (core changed)");
    perf_stats_add(&s_publish_stats, &publish_sample);
    if (msg_id < 0) {
        ESP_LOGW(TAG, "Publish failed");
        return;
    }
    ESP_LOGI(TAG, "Published to %s: %s", MQTT_LINK_TOPIC, payload);
}
