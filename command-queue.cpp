#include "command-queue.h"
#include <string.h>

CommandQueue cmdQueue;

void initCommandQueue() {
  memset(&cmdQueue, 0, sizeof(cmdQueue));
}

bool enqueueCommand(const char* cmd) {
  if (cmdQueue.count >= COMMAND_QUEUE_CAPACITY) return false;
  snprintf(cmdQueue.data[cmdQueue.tail], 16, "%s", cmd);
  cmdQueue.tail = (cmdQueue.tail + 1) % COMMAND_QUEUE_CAPACITY;
  cmdQueue.count++;
  return true;
}

bool dequeueCommand(char* outCmd) {
  if (cmdQueue.count == 0) return false;
  snprintf(outCmd, 16, "%s", cmdQueue.data[cmdQueue.head]);
  cmdQueue.head = (cmdQueue.head + 1) % COMMAND_QUEUE_CAPACITY;
  cmdQueue.count--;
  return true;
}

void clearCommandQueue() {
  cmdQueue.head = 0;
  cmdQueue.tail = 0;
  cmdQueue.count = 0;
}

bool isQueueFull() { return cmdQueue.count >= COMMAND_QUEUE_CAPACITY; }
bool isQueueEmpty() { return cmdQueue.count == 0; }
uint8_t getQueueCount() { return cmdQueue.count; }

bool peekQueue(char* outCmd) {
  if (cmdQueue.count == 0) return false;
  snprintf(outCmd, 16, "%s", cmdQueue.data[cmdQueue.head]);
  return true;
}