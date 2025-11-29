#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"

#include "driver/gpio.h"
#include "driver/ledc.h"

// ========= CONFIG SECTION =========

// Wi-Fi credentials
#define WIFI_SSID      "OpenIPC"
#define WIFI_PASS      "12345678"
#define MAX_RETRY      5

// Servo GPIOs (ESP32 *GPIO numbers*, not pin numbers)
#define PAN_GPIO       4   // pan servo signal on GPIO4
#define TILT_GPIO      5   // tilt servo signal on GPIO5

// LEDC settings for servos
#define PAN_CHANNEL    LEDC_CHANNEL_0
#define TILT_CHANNEL   LEDC_CHANNEL_1
#define SERVO_FREQ_HZ  50                // 50Hz -> 20ms period
#define SERVO_RES      LEDC_TIMER_10_BIT // 0..1023
#define SERVO_MAX_DUTY ((1 << 10) - 1)

#define SERVO_MIN_US   1000   // typical 0° pulse (us)
#define SERVO_MAX_US   2000   // typical 180° pulse (us)
#define SERVO_PERIOD_US 20000 // 1 / 50Hz = 20ms = 20000us

// UDP listener
#define UDP_PORT       5555
#define UDP_BUF_LEN    128

// Acceptable input range for yaw/pitch (degrees)
#define YAW_MIN_DEG    (-90.0f)
#define YAW_MAX_DEG    ( 90.0f)
#define PITCH_MIN_DEG  (-90.0f)
#define PITCH_MAX_DEG  ( 90.0f)

static const char *TAG = "HT_RX";

// ========= WIFI BITS =========
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
static int s_retry_num = 0;

static void event_handler(void* arg, esp_event_base_t event_base,
                          int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WIFI_EVENT_STA_START → esp_wifi_connect()");
        esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_connect error: 0x%x", err);
        }
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "WIFI_EVENT_STA_DISCONNECTED");
        if (s_retry_num < MAX_RETRY) {
            s_retry_num++;
            ESP_LOGI(TAG, "Retrying WiFi (%d/%d)...", s_retry_num, MAX_RETRY);
            esp_wifi_connect();
        } else {
            ESP_LOGE(TAG, "Max retries reached, setting WIFI_FAIL_BIT");
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Register event handlers
    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        &event_handler,
        NULL,
        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        &event_handler,
        NULL,
        &instance_got_ip));

    wifi_config_t wifi_config = { 0 };
    strcpy((char *)wifi_config.sta.ssid, WIFI_SSID);
    strcpy((char *)wifi_config.sta.password, WIFI_PASS);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wifi_config.sta.scan_method = WIFI_FAST_SCAN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "wifi_init_sta finished. SSID:%s", WIFI_SSID);

    EventBits_t bits = xEventGroupWaitBits(
            s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(15000));  // 15s timeout

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to AP: %s", WIFI_SSID);
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGE(TAG, "Failed to connect to AP: %s", WIFI_SSID);
    } else {
        ESP_LOGE(TAG, "Timed out waiting for WiFi connection");
    }
}

// ========= SERVO HELPERS =========

static uint32_t angle_to_duty(float angle_deg)
{
    // Clamp 0..180
    if (angle_deg < 0.0f) angle_deg = 0.0f;
    if (angle_deg > 180.0f) angle_deg = 180.0f;

    float pulse_us = SERVO_MIN_US +
                     (SERVO_MAX_US - SERVO_MIN_US) * (angle_deg / 180.0f);

    uint32_t duty = (uint32_t)((float)SERVO_MAX_DUTY * (pulse_us / SERVO_PERIOD_US));
    return duty;
}

static void servo_write_angle(ledc_channel_t channel, float angle_deg)
{
    uint32_t duty = angle_to_duty(angle_deg);
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, channel));
}

static void ledc_servo_init(void)
{
    // Just in case, reset pins
    gpio_reset_pin(PAN_GPIO);
    gpio_reset_pin(TILT_GPIO);
    gpio_set_direction(PAN_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_direction(TILT_GPIO, GPIO_MODE_OUTPUT);

    ledc_timer_config_t timer_conf = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .duty_resolution  = SERVO_RES,
        .timer_num        = LEDC_TIMER_0,
        .freq_hz          = SERVO_FREQ_HZ,
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_conf));

    ledc_channel_config_t pan_conf = {
        .gpio_num       = PAN_GPIO,
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = PAN_CHANNEL,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = LEDC_TIMER_0,
        .duty           = 0,
        .hpoint         = 0,
        .flags.output_invert = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&pan_conf));

    ledc_channel_config_t tilt_conf = {
        .gpio_num       = TILT_GPIO,
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = TILT_CHANNEL,
        .intr_type      = LEDC_INTR_DISABLE,
        .timer_sel      = LEDC_TIMER_0,
        .duty           = 0,
        .hpoint         = 0,
        .flags.output_invert = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&tilt_conf));

    ESP_LOGI(TAG, "Servo PWM initialized on GPIO%d (pan), GPIO%d (tilt)",
             PAN_GPIO, TILT_GPIO);

    // center servos to start
    servo_write_angle(PAN_CHANNEL, 90.0f);
    servo_write_angle(TILT_CHANNEL, 90.0f);
}

// Map yaw/pitch (−90..+90) to servo angles (0..180)
static void map_yaw_pitch_to_servos(float yaw_deg, float pitch_deg,
                                    float *pan_angle, float *tilt_angle)
{
    // Clamp yaw/pitch
    if (yaw_deg < YAW_MIN_DEG)   yaw_deg   = YAW_MIN_DEG;
    if (yaw_deg > YAW_MAX_DEG)   yaw_deg   = YAW_MAX_DEG;
    if (pitch_deg < PITCH_MIN_DEG) pitch_deg = PITCH_MIN_DEG;
    if (pitch_deg > PITCH_MAX_DEG) pitch_deg = PITCH_MAX_DEG;

    // Simple mapping: −90 → 0°, 0 → 90°, +90 → 180°
    *pan_angle  = yaw_deg   + 90.0f;
    *tilt_angle = pitch_deg + 90.0f;
}

// ========= UDP SERVER TASK =========

static void udp_server_task(void *pvParameters)
{
    char rx_buffer[UDP_BUF_LEN];
    char addr_str[64];
    int addr_family = AF_INET;
    int ip_protocol = IPPROTO_IP;

    struct sockaddr_in dest_addr;
    dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(UDP_PORT);

    int sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
    if (sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "Socket created, binding to port %d", UDP_PORT);

    int err = bind(sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err < 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        close(sock);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "Socket bound, waiting for data...");

    while (1) {
        struct sockaddr_in source_addr;
        socklen_t socklen = sizeof(source_addr);
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer) - 1, 0,
                           (struct sockaddr *)&source_addr, &socklen);

        if (len < 0) {
            ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
            break;
        } else if (len == 0) {
            // No data
            continue;
        } else {
            rx_buffer[len] = 0; // Null-terminate
            inet_ntoa_r(source_addr.sin_addr, addr_str, sizeof(addr_str) - 1);
            ESP_LOGI(TAG, "Received %d bytes from %s: '%s'",
                     len, addr_str, rx_buffer);

            // Expect "yaw,pitch"
            char *token;
            char *saveptr;
            float yaw_deg = 0.0f;
            float pitch_deg = 0.0f;
            int field = 0;

            token = strtok_r(rx_buffer, ",", &saveptr);
            while (token != NULL) {
                if (field == 0) {
                    yaw_deg = strtof(token, NULL);
                } else if (field == 1) {
                    pitch_deg = strtof(token, NULL);
                    break; // ignore any extra fields
                }
                field++;
                token = strtok_r(NULL, ",", &saveptr);
            }

            ESP_LOGI(TAG, "Parsed yaw=%.2f, pitch=%.2f", yaw_deg, pitch_deg);

            float pan_angle, tilt_angle;
            map_yaw_pitch_to_servos(yaw_deg, pitch_deg, &pan_angle, &tilt_angle);

            ESP_LOGI(TAG, "Mapped to pan=%.2f°, tilt=%.2f°", pan_angle, tilt_angle);

            servo_write_angle(PAN_CHANNEL,  pan_angle);
            servo_write_angle(TILT_CHANNEL, tilt_angle);
        }
    }

    ESP_LOGE(TAG, "UDP task exiting, closing socket");
    if (sock != -1) {
        shutdown(sock, 0);
        close(sock);
    }
    vTaskDelete(NULL);
}

// ========= MAIN =========

void app_main(void)
{
    ESP_LOGI(TAG, "Headtracking RX starting…");

    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    // Connect to Wi-Fi
    wifi_init_sta();

    // Init servos
    ledc_servo_init();

    // Start UDP listener
    xTaskCreate(udp_server_task, "udp_server", 4096, NULL, 5, NULL);

    // app_main can idle now
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
