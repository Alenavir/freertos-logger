#pragma once
#include <stdint.h>

typedef struct {
  uint32_t timestamp_ms;
  float    temperature;
  float    pressure;
} sample_t;

// ---------- Флаги состояния (event group) ----------
#define SD_READY      (1 << 0)   // файл открыт, запись идёт
#define SD_ERROR      (1 << 1)   // карта пропала / ошибка записи
#define SENSOR_FAULT  (1 << 2)   // датчик не отвечает
#define SD_FAIL_SIM   (1 << 3)   // имитация сбоя карты (команды f / r)