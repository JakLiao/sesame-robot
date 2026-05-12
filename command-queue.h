#pragma once

#include <Arduino.h>
#include <stdint.h>

#define COMMAND_QUEUE_CAPACITY 8

typedef struct {
  char data[COMMAND_QUEUE_CAPACITY][16];
  uint8_t head;
  uint8_t tail;
  uint8_t count;
  char currentCmd[16];
} CommandQueue;

extern CommandQueue cmdQueue;

void initCommandQueue();
bool enqueueCommand(const char* cmd);
bool dequeueCommand(char* outCmd);
void clearCommandQueue();
bool isQueueFull();
bool isQueueEmpty();
uint8_t getQueueCount();
bool peekQueue(char* outCmd);
const char* getCurrentCommand();
void clearCurrentCommand();