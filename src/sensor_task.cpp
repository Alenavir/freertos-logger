#include <Arduino.h>
#include <Adafruit_BMP085.h>
#include <esp_task_wdt.h>
#include "app_config.h"
#include "shared.h"
#include "sensor_task.h"

static Adafruit_BMP085 bmp;

bool sensorInit() {
  return bmp.begin();
}

void sensorTask(void *pvParameters) {
  esp_task_wdt_add(NULL);
  TickType_t lastWake = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(SENSOR_PERIOD_MS);

  while (true) {
    sample_t s;
    s.timestamp_ms = millis();

    if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(I2C_TIMEOUT_SENSOR_MS)) == pdTRUE) {
      s.temperature = bmp.readTemperature();
      s.pressure    = bmp.readPressure() / 100.0;
      xSemaphoreGive(i2cMutex);

      xEventGroupClearBits(statusGroup, SENSOR_FAULT);

      if (xQueueSend(logQueue, &s, 0) != pdTRUE) {
        lostSamples++;
      }
      uint32_t waiting = uxQueueMessagesWaiting(logQueue);
      if (waiting > queuePeak) queuePeak = waiting;

      xQueueOverwrite(dispQueue, &s);
    } else {
      xEventGroupSetBits(statusGroup, SENSOR_FAULT);
      lostSamples++;
    }

    esp_task_wdt_reset();
    vTaskDelayUntil(&lastWake, period);
  }
}
