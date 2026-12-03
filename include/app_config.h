#pragma once
#include <Arduino.h>

// ---------- Пины ----------
constexpr int PIN_I2C_SDA = 21;
constexpr int PIN_I2C_SCL = 22;
constexpr int PIN_SD_CS   = 5;

// ---------- Дисплей ----------
constexpr int     OLED_WIDTH  = 128;
constexpr int     OLED_HEIGHT = 64;
constexpr uint8_t OLED_ADDR   = 0x3C;

// ---------- Периоды (мс) ----------
constexpr uint32_t SENSOR_PERIOD_MS  = 100;
constexpr uint32_t DISPLAY_PERIOD_MS = 300;
constexpr uint32_t DIAG_PERIOD_MS    = 4000;
constexpr uint32_t SD_RETRY_MS       = 2000;
constexpr uint32_t SD_FLUSH_MS       = 2000;

// ---------- Таймауты мьютекса I2C (мс) ----------
constexpr uint32_t I2C_TIMEOUT_SENSOR_MS  = 50;
constexpr uint32_t I2C_TIMEOUT_DISPLAY_MS = 200;

// ---------- Очереди ----------
constexpr int LOG_QUEUE_DEPTH  = 32;
constexpr int DISP_QUEUE_DEPTH = 1;

// ---------- SD ----------
constexpr size_t   SD_BLOCK_SIZE     = 512;
constexpr uint32_t SD_MAX_FILE_BYTES = 20000;   
#define CSV_HEADER "timestamp_ms,temperature,pressure\n"

// ---------- Задачи: стек (байт) и приоритет ----------
constexpr uint32_t STACK_SENSOR  = 3072;
constexpr uint32_t STACK_SD      = 4096;
constexpr uint32_t STACK_DISPLAY = 4096;
constexpr uint32_t STACK_DIAG    = 3072;

constexpr int PRIO_SENSOR  = 3;
constexpr int PRIO_SD      = 2;
constexpr int PRIO_DISPLAY = 1;
constexpr int PRIO_DIAG    = 1;