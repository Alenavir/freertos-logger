#include <Arduino.h>
#include <esp_task_wdt.h>
#include "app_config.h"
#include "shared.h"
#include "diag_task.h"

void diagTask(void *pvParameters) {
  esp_task_wdt_add(NULL);
  while (true) {
    esp_task_wdt_reset();
    Serial.println("---------- ДИАГНОСТИКА ----------");
    Serial.printf("Стек Sensor : %u байт свободно из %u\n",
                  (unsigned)uxTaskGetStackHighWaterMark(sensorHandle), (unsigned)STACK_SENSOR);
    Serial.printf("Стек SD     : %u байт свободно из %u\n",
                  (unsigned)uxTaskGetStackHighWaterMark(sdHandle), (unsigned)STACK_SD);
    Serial.printf("Стек Display: %u байт свободно из %u\n",
                  (unsigned)uxTaskGetStackHighWaterMark(displayHandle), (unsigned)STACK_DISPLAY);
    Serial.printf("Очередь: пик %u из %d\n", (unsigned)queuePeak, LOG_QUEUE_DEPTH);
    Serial.printf("Потеряно: %lu, строк: %lu, ошибок SD: %lu\n",
                  (unsigned long)lostSamples,
                  (unsigned long)writtenRows,
                  (unsigned long)sdErrors);
    Serial.printf("Свободная куча: %u байт\n", (unsigned)ESP.getFreeHeap());
    Serial.println("---------------------------------");
    vTaskDelay(pdMS_TO_TICKS(DIAG_PERIOD_MS));
  }
}
