#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_task_wdt.h>
#include "app_config.h"
#include "shared.h"
#include "display_task.h"

static Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

bool displayInit() {
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) return false;
  display.clearDisplay();
  display.display();
  return true;
}

void displayTask(void *pvParameters) {
  esp_task_wdt_add(NULL);
  sample_t s;
  TickType_t lastWake = xTaskGetTickCount();

  while (true) {
    if (xQueuePeek(dispQueue, &s, 0) == pdTRUE) {
      if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(I2C_TIMEOUT_DISPLAY_MS)) == pdTRUE) {
        EventBits_t bits = xEventGroupGetBits(statusGroup);

        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(SSD1306_WHITE);

        display.setCursor(0, 0);
        display.printf("T: %.1f C", s.temperature);
        display.setCursor(0, 16);
        display.printf("P: %.1f hPa", s.pressure);

        display.setCursor(0, 32);
        display.printf("SD:%s Rows:%lu",
                       (bits & SD_READY) ? "OK" : "ERR",
                       (unsigned long)writtenRows);

        display.setCursor(0, 48);
        display.printf("Lost:%lu %s", (unsigned long)lostSamples,
                       (bits & SENSOR_FAULT) ? "SENS!" : "");

        display.display();
        xSemaphoreGive(i2cMutex);
      }
    }
    esp_task_wdt_reset();
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
  }
}
