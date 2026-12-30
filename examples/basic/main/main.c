// Minimal xzg_automation example: one rule ("every 10 s write a log line") with a port that only supplies a clock and a log.
// Blocks whose port callbacks are NULL fail with "err:unsupported"; a real application fills in zb/ble/ir/mqtt as needed.
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xzg_automation.h"

static const char *TAG = "automation_example";

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static void log_line(uint8_t rule, const char *line) { ESP_LOGI(TAG, "rule %u: %s", rule, line); }
static void state(uint8_t rule, const char *res, uint8_t tt, uint8_t tc)
{
    ESP_LOGI(TAG, "rule %u -> %s (trigger %u, false condition %u)", rule, res, tt, tc);   // 255 = none
}

static const au_port_t s_port = {.now_ms = now_ms, .log = log_line, .state = state};

static const char RULES[] =
    "{\"v\":1,\"rules\":[{\"id\":1,\"name\":\"tick\",\"when\":[{\"t\":\"every\",\"s\":10}],"
    "\"do\":[{\"a\":\"log\",\"text\":\"hello from rule 1\"}]}]}";

void app_main(void)
{
    const au_limits_t lim = AU_LIMITS_SMALL;
    au_err_t err = {0};
    au_set_t *set = au_compile(RULES, strlen(RULES), &lim, AU_BLK_SYS, &err);
    if (!set) {
        ESP_LOGE(TAG, "compile failed: %s", au_err_name(err.code));
        return;
    }
    au_engine_init(&s_port);
    au_engine_swap(set);   // the engine owns the set now
    au_engine_enable(1, true);
    for (;;) {
        uint32_t next = au_engine_tick(now_ms());
        vTaskDelay(pdMS_TO_TICKS(next < 1000 ? next + 1 : 1000));
    }
}
