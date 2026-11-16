#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "esp_http_client.h"

#define WIFI_SSID   "hola"
#define WIFI_PASS   "pipopipo"
#define SERVER_URL  "http://172.30.246.126:5000/api/button"

typedef struct {
    gpio_num_t  pin;
    const char *color;
} button_t;

static const button_t BUTTONS[] = {
    { GPIO_NUM_4,  "red"   },
    { GPIO_NUM_5,  "green" },
    { GPIO_NUM_18, "blue"  },
};
#define NUM_BUTTONS (sizeof(BUTTONS) / sizeof(BUTTONS[0]))

static const char *TAG = "app";
static EventGroupHandle_t wifi_events;
#define CONNECTED_BIT BIT0
static QueueHandle_t btn_queue;

/* ---------- Wi-Fi (same as before) ---------- */
static void wifi_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, CONNECTED_BIT);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_events, CONNECTED_BIT);
    }
}

static void wifi_init(void)
{
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_handler, NULL));

    wifi_config_t wc = { 0 };
    strcpy((char *)wc.sta.ssid, WIFI_SSID);
    strcpy((char *)wc.sta.password, WIFI_PASS);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
    ESP_ERROR_CHECK(esp_wifi_start());
}

/* ---------- Buttons: one ISR, the arg is the index in BUTTONS[] ---------- */
static void IRAM_ATTR btn_isr(void *arg)
{
    uint32_t idx = (uint32_t)arg;
    xQueueSendFromISR(btn_queue, &idx, NULL);
}

static void button_init(void)
{
    btn_queue = xQueueCreate(8, sizeof(uint32_t));
    gpio_install_isr_service(0);

    for (uint32_t i = 0; i < NUM_BUTTONS; i++) {
        gpio_config_t io = {
            .pin_bit_mask = 1ULL << BUTTONS[i].pin,
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .intr_type = GPIO_INTR_NEGEDGE,
        };
        gpio_config(&io);
        gpio_isr_handler_add(BUTTONS[i].pin, btn_isr, (void *)i);
    }
}

/* ---------- HTTP POST ---------- */
static void send_to_server(const char *color)
{
    char body[80];
    snprintf(body, sizeof(body), "{\"device\":\"esp32-1\",\"color\":\"%s\"}", color);

    esp_http_client_config_t cfg = { .url = SERVER_URL, .method = HTTP_METHOD_POST, .timeout_ms = 5000 };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    esp_http_client_set_header(c, "Content-Type", "application/json");
    esp_http_client_set_post_field(c, body, strlen(body));

    esp_err_t err = esp_http_client_perform(c);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "%s -> status=%d", color, esp_http_client_get_status_code(c));
    else
        ESP_LOGE(TAG, "POST failed: %s", esp_err_to_name(err));
    esp_http_client_cleanup(c);
}

/* ---------- Task ---------- */
static void button_task(void *arg)
{
    uint32_t idx;
    for (;;) {
        if (xQueueReceive(btn_queue, &idx, portMAX_DELAY)) {
            vTaskDelay(pdMS_TO_TICKS(50));                        // debounce
            if (gpio_get_level(BUTTONS[idx].pin) == 0) {          // still pressed
                xEventGroupWaitBits(wifi_events, CONNECTED_BIT, pdFALSE, pdTRUE, portMAX_DELAY);
                send_to_server(BUTTONS[idx].color);
            }
            xQueueReset(btn_queue);
        }
    }
}

void app_main(void)
{
    esp_err_t r = nvs_flash_init();
    if (r == ESP_ERR_NVS_NO_FREE_PAGES || r == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        r = nvs_flash_init();
    }
    ESP_ERROR_CHECK(r);

    wifi_init();
    button_init();
    xTaskCreate(button_task, "button_task", 4096, NULL, 5, NULL);
}
