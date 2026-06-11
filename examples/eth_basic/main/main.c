/*
 * Minimal esp_smoltcp bring-up: WiFi STA, DHCP, log the IP.
 *
 * Demonstrates the user contract:
 *   1. App initializes and starts WiFi STA (SSID / password live here
 *      in the app — esp_smoltcp doesn't care about credentials).
 *   2. esp_smoltcp_init() + esp_smoltcp_attach_wifi() and you're
 *      online — DHCP starts automatically once the STA associates.
 *   3. From here on, BSD sockets just work.
 *
 * Set your WiFi credentials via menuconfig or sdkconfig.defaults:
 *   CONFIG_WIFI_SSID / CONFIG_WIFI_PASSWORD
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "esp_smoltcp.h"

static const char *TAG = "wifi_basic";

#ifndef CONFIG_WIFI_SSID
#define CONFIG_WIFI_SSID "myssid"
#endif
#ifndef CONFIG_WIFI_PASSWORD
#define CONFIG_WIFI_PASSWORD "mypassword"
#endif

static void on_evt(esp_smoltcp_iface_t iface, esp_smoltcp_event_t evt, void *user)
{
    (void)user;
    if (evt == ESP_SMOLTCP_EVT_GOT_IP) {
        uint32_t ip = esp_smoltcp_get_ipv4(iface);
        uint8_t b[4]; memcpy(b, &ip, 4);
        ESP_LOGI(TAG, "iface=%d got IP %u.%u.%u.%u", (int)iface,
                 b[0], b[1], b[2], b[3]);
    }
}

static void start_wifi(void)
{
    /* esp_netif_init is required internally by esp_wifi even though
     * the actual data plane goes through smoltcp, not lwIP. We do NOT
     * call esp_netif_create_default_wifi_sta() — that would register
     * lwIP's RX path which we want to bypass entirely. */
    ESP_ERROR_CHECK(esp_netif_init());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t sta_cfg = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    /* Copy SSID/password — must not exceed field sizes. */
    strncpy((char *)sta_cfg.sta.ssid, CONFIG_WIFI_SSID,
            sizeof(sta_cfg.sta.ssid) - 1);
    strncpy((char *)sta_cfg.sta.password, CONFIG_WIFI_PASSWORD,
            sizeof(sta_cfg.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* esp_wifi_connect() is called here to initiate the first association.
     * On disconnect, esp_smoltcp_attach_wifi's event handler auto-reconnects. */
    ESP_ERROR_CHECK(esp_wifi_connect());
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    start_wifi();

    ESP_ERROR_CHECK(esp_smoltcp_init());
    esp_smoltcp_register_event_cb(on_evt, NULL);
    ESP_ERROR_CHECK(esp_smoltcp_attach_wifi());

    if (esp_smoltcp_wait_for_ip(ESP_SMOLTCP_IFACE_WIFI, 15000) == ESP_OK) {
        ESP_LOGI(TAG, "online — BSD sockets are now functional");
    } else {
        ESP_LOGW(TAG, "no IP after 15 s — check WiFi credentials / AP");
    }
}
