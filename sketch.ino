#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_BMP085.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <esp_task_wdt.h>

const int SD_CS_PIN = 5;

Adafruit_BMP085 bmp;
Adafruit_SSD1306 display(128, 64, &Wire, -1);

typedef struct {
  uint32_t timestamp_ms;
  float    temperature;
  float    pressure;
} sample_t;

QueueHandle_t logQueue;
QueueHandle_t dispQueue;
SemaphoreHandle_t i2cMutex;
EventGroupHandle_t statusGroup;

// ---------- Флаги состояния ----------
#define SD_READY      (1 << 0)   // файл открыт, запись идёт
#define SD_ERROR      (1 << 1)   // карта пропала / ошибка записи
#define SENSOR_FAULT  (1 << 2)   // датчик не отвечает
#define SD_FAIL_SIM   (1 << 3)   // имитация сбоя карты (команды f / r)

// Счётчики 
volatile uint32_t lostSamples = 0;
volatile uint32_t writtenRows = 0;

volatile uint32_t queuePeak   = 0;   // максимум заполнения logQueue
volatile uint32_t sdErrors    = 0;   // сколько раз запись не удалась

TaskHandle_t sensorHandle, sdHandle, displayHandle;

const size_t   BLOCK_SIZE     = 512;
const uint32_t MAX_FILE_BYTES = 20000; 
const char*    CSV_HEADER     = "timestamp_ms,temperature,pressure\n";

uint32_t fileIndex = 0;

// ---------- Работа с флагами ----------
void setSdOk() {
  xEventGroupClearBits(statusGroup, SD_ERROR);
  xEventGroupSetBits(statusGroup, SD_READY);
}

void setSdError() {
  xEventGroupClearBits(statusGroup, SD_READY);
  xEventGroupSetBits(statusGroup, SD_ERROR);
}

// ---------- Задача датчика ----------
void sensorTask(void *pvParameters) {
  esp_task_wdt_add(NULL); 

  TickType_t lastWake = xTaskGetTickCount();
  const TickType_t period = pdMS_TO_TICKS(400);

  while (true) {
    sample_t s;
    s.timestamp_ms = millis();

    if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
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

// ---------- Вспомогательные функции SD ----------
bool openNewFile(File &file) {
  char name[24];
  do {
    snprintf(name, sizeof(name), "/log_%04lu.csv", (unsigned long)fileIndex++);
  } while (SD.exists(name));

  file = SD.open(name, FILE_WRITE);
  if (!file) return false;
  if (file.print(CSV_HEADER) == 0) { file.close(); return false; }
  Serial.printf("Открыт файл %s\n", name);
  return true;
}

// Записать блок на карту. false = ошибка.
bool writeBlock(File &file, const char *data, size_t len) {
  if (xEventGroupGetBits(statusGroup) & SD_FAIL_SIM) return false;   // имитация сбоя
  return file.write((const uint8_t*)data, len) == len;
}

// Консольные команды для имитации сбоя
void checkConsole() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'f') {
      xEventGroupSetBits(statusGroup, SD_FAIL_SIM);
      Serial.println(">>> Карта «выдернута»");
    }
    if (c == 'r') {
      xEventGroupClearBits(statusGroup, SD_FAIL_SIM);
      Serial.println(">>> Карта «вставлена»");
    }
  }
}

// ---------- Задача записи на SD ----------
void sdTask(void *pvParameters) {
  esp_task_wdt_add(NULL);

  File file;
  char buf[BLOCK_SIZE + 64];
  size_t bufLen = 0;
  uint32_t rowsInBuf = 0;      // сколько строк сейчас лежит в буфере
  uint32_t fileBytes = 0;
  bool fileOpen = false;

  TickType_t lastFlush = xTaskGetTickCount();
  TickType_t lastRetry = 0;

  sample_t s;
  while (true) {
    checkConsole();
    esp_task_wdt_reset();

    // Файл не открыт: очередь не читается, только пробуется переподключиться
    if (!fileOpen) {
      setSdError();
      if ((xTaskGetTickCount() - lastRetry) >= pdMS_TO_TICKS(2000)) {
        lastRetry = xTaskGetTickCount();
        SD.end();
        bool simFail = xEventGroupGetBits(statusGroup) & SD_FAIL_SIM;
        if (!simFail && SD.begin(SD_CS_PIN) && openNewFile(file)) {
          fileOpen  = true;
          fileBytes = 0;
          setSdOk();
          Serial.println("SD: запись возобновлена");
        } else {
          Serial.println("SD: нет карты, повтор через 2 с");
        }
      }
      vTaskDelay(pdMS_TO_TICKS(100));   
      continue;                         
    }

    // Файл открыт: ждёт отсчёт и добавляет строку в буфер
    if (xQueueReceive(logQueue, &s, pdMS_TO_TICKS(200)) == pdTRUE) {
      int n = snprintf(buf + bufLen, sizeof(buf) - bufLen, "%lu,%.2f,%.2f\n",
                       (unsigned long)s.timestamp_ms, s.temperature, s.pressure);
      if (n > 0) {
        bufLen += n;
        rowsInBuf++;
      }
    }

    // Буфер набрался, пишет блок
    if (bufLen >= BLOCK_SIZE) {
      if (writeBlock(file, buf, bufLen)) {
        fileBytes  += bufLen;
        writtenRows += rowsInBuf; 
        bufLen = 0;
        rowsInBuf = 0;
      } else {
        Serial.println("SD: ошибка записи!");
        sdErrors++;
        file.close();
        fileOpen = false;
        setSdError();
        // буфер НЕ сбрасывается: уйдёт в новый файл после переподключения
      }
    }

    // Ротация по размеру
    if (fileOpen && fileBytes >= MAX_FILE_BYTES) {
      file.close();
      if (openNewFile(file)) {
        fileBytes = 0;
      } else {
        fileOpen = false;
        setSdError();
      }
    }

    // Периодический flush и статистика
    if (fileOpen && (xTaskGetTickCount() - lastFlush) >= pdMS_TO_TICKS(2000)) {
      file.flush();
      lastFlush = xTaskGetTickCount();
      EventBits_t bits = xEventGroupGetBits(statusGroup);
      Serial.printf("Строк: %lu, очередь: %u, потеряно: %lu, SD: %s\n",
                    (unsigned long)writtenRows,
                    (unsigned)uxQueueMessagesWaiting(logQueue),
                    (unsigned long)lostSamples,
                    (bits & SD_READY) ? "OK" : "ОШИБКА");
    }
  }
}

// ---------- Задача дисплея ----------
void displayTask(void *pvParameters) {
  esp_task_wdt_add(NULL);

  sample_t s;
  TickType_t lastWake = xTaskGetTickCount();

  while (true) {
    if (xQueuePeek(dispQueue, &s, 0) == pdTRUE) {
      if (xSemaphoreTake(i2cMutex, pdMS_TO_TICKS(200)) == pdTRUE) {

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
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(300));
  }
}

void diagTask(void *pvParameters) {
  esp_task_wdt_add(NULL);
  while (true) {
    esp_task_wdt_reset();
    Serial.println("---------- ДИАГНОСТИКА ----------");
    Serial.printf("Стек Sensor : %u байт свободно из 3072\n",
                  (unsigned)uxTaskGetStackHighWaterMark(sensorHandle));
    Serial.printf("Стек SD     : %u байт свободно из 4096\n",
                  (unsigned)uxTaskGetStackHighWaterMark(sdHandle));
    Serial.printf("Стек Display: %u байт свободно из 4096\n",
                  (unsigned)uxTaskGetStackHighWaterMark(displayHandle));
    Serial.printf("Очередь: пик %u из 32\n", (unsigned)queuePeak);
    Serial.printf("Потеряно: %lu, строк: %lu, ошибок SD: %lu\n",
                  (unsigned long)lostSamples,
                  (unsigned long)writtenRows,
                  (unsigned long)sdErrors);
    Serial.printf("Свободная куча: %u байт\n", (unsigned)ESP.getFreeHeap());
    Serial.println("---------------------------------");
    vTaskDelay(pdMS_TO_TICKS(3000));
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);

  if (!bmp.begin()) {
    Serial.println("BMP180 не найден!");
    while (true) { delay(1000); }
  }

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 не найден!");
    while (true) { delay(1000); }
  }
  display.clearDisplay();
  display.display();

  statusGroup = xEventGroupCreate();

  logQueue  = xQueueCreate(32, sizeof(sample_t));
  dispQueue = xQueueCreate(1, sizeof(sample_t));
  i2cMutex  = xSemaphoreCreateMutex();

  xTaskCreate(sensorTask,  "Sensor",  3072, NULL, 3, &sensorHandle);
  xTaskCreate(sdTask,      "SD",      4096, NULL, 2, &sdHandle);
  xTaskCreate(displayTask, "Display", 4096, NULL, 1, &displayHandle);
  xTaskCreate(diagTask,    "Diag",    3072, NULL, 1, NULL);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}