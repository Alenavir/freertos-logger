#include <Arduino.h>
#include <Wire.h>
#include "app_config.h"
#include "shared.h"
#include "sensor_task.h"
#include "sd_task.h"
#include "display_task.h"
#include "diag_task.h"

QueueHandle_t      logQueue;
QueueHandle_t      dispQueue;
SemaphoreHandle_t  i2cMutex;
EventGroupHandle_t statusGroup;

volatile uint32_t lostSamples = 0;
volatile uint32_t writtenRows = 0;
volatile uint32_t queuePeak   = 0;
volatile uint32_t sdErrors    = 0;

TaskHandle_t sensorHandle;
TaskHandle_t sdHandle;
TaskHandle_t displayHandle;

static void halt(const char *msg) {
  Serial.println(msg);
  while (true) { delay(1000); }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

  if (!sensorInit())  halt("BMP180 не найден!");
  if (!displayInit()) halt("SSD1306 не найден!");

  statusGroup = xEventGroupCreate();
  logQueue    = xQueueCreate(LOG_QUEUE_DEPTH, sizeof(sample_t));
  dispQueue   = xQueueCreate(DISP_QUEUE_DEPTH, sizeof(sample_t));
  i2cMutex    = xSemaphoreCreateMutex();

  if (!statusGroup || !logQueue || !dispQueue || !i2cMutex) {
    halt("Не хватило памяти под очереди/мьютекс!");
  }

  xTaskCreate(sensorTask,  "Sensor",  STACK_SENSOR,  NULL, PRIO_SENSOR,  &sensorHandle);
  xTaskCreate(sdTask,      "SD",      STACK_SD,      NULL, PRIO_SD,      &sdHandle);
  xTaskCreate(displayTask, "Display", STACK_DISPLAY, NULL, PRIO_DISPLAY, &displayHandle);
  xTaskCreate(diagTask,    "Diag",    STACK_DIAG,    NULL, PRIO_DIAG,    NULL);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
