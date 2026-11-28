#include "presence.h"

#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "presence";

/* Relative change of the mean CSI power that counts as motion. */
#define CSI_MOTION_REL_THRESHOLD 0.25f

static volatile bool s_receiving;
static volatile bool s_have_baseline;
static volatile float s_baseline;
static volatile TickType_t s_last_motion_tick;

static void csi_rx_cb(void *ctx, wifi_csi_info_t *info)
{
    (void)ctx;
    if (!info || !info->buf || info->len < 16) return;

    uint32_t sum = 0;
    for (int i = 0; i < info->len; i++) {
        int v = info->buf[i];
        sum += (uint32_t)(v * v);
    }
    float mean = (float)sum / (float)info->len;

    s_receiving = true;

    if (!s_have_baseline) {
        s_baseline = mean;
        s_have_baseline = true;
        return;
    }

    float diff = mean - s_baseline;
    if (diff < 0.0f) diff = -diff;
    float rel = diff / (s_baseline + 1.0f);

    if (rel > CSI_MOTION_REL_THRESHOLD) {
        s_last_motion_tick = xTaskGetTickCount();
        /* Follow the new channel quickly so the next static phase is
         * measured against the moved environment. */
        s_baseline = s_baseline * 0.8f + mean * 0.2f;
    } else {
        /* Slowly adapt to slow drift while nobody is moving. */
        s_baseline = s_baseline * 0.995f + mean * 0.005f;
    }
}

esp_err_t presence_init(void)
{
    s_receiving = false;
    s_have_baseline = false;
    s_baseline = 0.0f;
    s_last_motion_tick = xTaskGetTickCount();

    wifi_csi_config_t csi = {0};
#if CONFIG_SOC_WIFI_HE_SUPPORT
    csi.enable = 1;
    csi.acquire_csi_legacy = 1;
    csi.acquire_csi_force_lltf = 1;
    csi.acquire_csi_ht20 = 1;
    csi.acquire_csi_ht40 = 1;
    csi.acquire_csi_su = 1;
    csi.val_scale_cfg = 2;
#else
    csi.lltf_en = true;
    csi.htltf_en = true;
    csi.channel_filter_en = true;
    csi.manu_scale = false;
#endif
    esp_err_t err = esp_wifi_set_csi_config(&csi);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not configure CSI: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_csi_rx_cb(csi_rx_cb, NULL);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not register CSI callback: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_set_csi(true);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not enable CSI: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "Wi-Fi CSI presence detection enabled");
    return ESP_OK;
}

bool presence_receiving(void)
{
    return s_receiving;
}

TickType_t presence_last_motion_tick(void)
{
    return s_last_motion_tick;
}

void presence_note_activity(void)
{
    s_last_motion_tick = xTaskGetTickCount();
}