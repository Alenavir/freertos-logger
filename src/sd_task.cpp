#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <esp_task_wdt.h>
#include "app_config.h"
#include "shared.h"
#include "sd_task.h"

static uint32_t fileIndex = 0;

static void setSdOk() {
  xEventGroupClearBits(statusGroup, SD_ERROR);
  xEventGroupSetBits(statusGroup, SD_READY);
}

static void setSdError() {
  xEventGroupClearBits(statusGroup, SD_READY);
  xEventGroupSetBits(statusGroup, SD_ERROR);
}

// Открыть новый файл с заголовком. true = успех.
static bool openNewFile(File &file) {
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
static bool writeBlock(File &file, const char *data, size_t len) {
  if (xEventGroupGetBits(statusGroup) & SD_FAIL_SIM) return false;
  return file.write((const uint8_t *)data, len) == len;
}

// Консольные команды для имитации сбоя: f / r
static void checkConsole() {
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

void sdTask(void *pvParameters) {
  esp_task_wdt_add(NULL);

  File file;
  char buf[SD_BLOCK_SIZE + 64];
  size_t   bufLen = 0;
  uint32_t rowsInBuf = 0;
  uint32_t fileBytes = 0;
  bool     fileOpen = false;

  TickType_t lastFlush = xTaskGetTickCount();
  TickType_t lastRetry = 0;

  sample_t s;
  while (true) {
    checkConsole();
    esp_task_wdt_reset();

    // Файл не открыт: очередь не читается, только пробует переподключиться
    if (!fileOpen) {
      setSdError();
      if ((xTaskGetTickCount() - lastRetry) >= pdMS_TO_TICKS(SD_RETRY_MS)) {
        lastRetry = xTaskGetTickCount();
        SD.end();
        bool simFail = xEventGroupGetBits(statusGroup) & SD_FAIL_SIM;
        if (!simFail && SD.begin(PIN_SD_CS) && openNewFile(file)) {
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

    // Файл открыт: ждёт отсчёт, добавляет строку в буфер
    if (xQueueReceive(logQueue, &s, pdMS_TO_TICKS(200)) == pdTRUE) {
      int n = snprintf(buf + bufLen, sizeof(buf) - bufLen, "%lu,%.2f,%.2f\n",
                       (unsigned long)s.timestamp_ms, s.temperature, s.pressure);
      if (n > 0) {
        bufLen += n;
        rowsInBuf++;
      }
    }

    // Буфер набрался, пишет блок
    if (bufLen >= SD_BLOCK_SIZE) {
      if (writeBlock(file, buf, bufLen)) {
        fileBytes   += bufLen;
        writtenRows += rowsInBuf;
        bufLen = 0;
        rowsInBuf = 0;
      } else {
        Serial.println("SD: ошибка записи!");
        sdErrors++;
        file.close();
        fileOpen = false;
        setSdError();
        // буфер сохраняется: уйдёт в новый файл
      }
    }

    // Ротация по размеру
    if (fileOpen && fileBytes >= SD_MAX_FILE_BYTES) {
      file.close();
      if (openNewFile(file)) {
        fileBytes = 0;
      } else {
        fileOpen = false;
        setSdError();
      }
    }

    // Периодический flush и статистика
    if (fileOpen && (xTaskGetTickCount() - lastFlush) >= pdMS_TO_TICKS(SD_FLUSH_MS)) {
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
