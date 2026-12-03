#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "types.h"

// Объекты определены в main.cpp
extern QueueHandle_t      logQueue;
extern QueueHandle_t      dispQueue;
extern SemaphoreHandle_t  i2cMutex;
extern EventGroupHandle_t statusGroup;

extern volatile uint32_t lostSamples;
extern volatile uint32_t writtenRows;
extern volatile uint32_t queuePeak;
extern volatile uint32_t sdErrors;

extern TaskHandle_t sensorHandle;
extern TaskHandle_t sdHandle;
extern TaskHandle_t displayHandle;