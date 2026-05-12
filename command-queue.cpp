#include "command-queue.h"
#include <string.h>

CommandQueue cmdQueue;

void initCommandQueue() {
  memset(&cmdQueue, 0, sizeof(cmdQueue));
  Serial.println("[QUEUE] initCommandQueue done");
}

bool enqueueCommand(const char* cmd) {
  Serial.printf("[QUEUE] enqueueCommand called: %s, count before: %d, capacity: %d\n", cmd, cmdQueue.count, COMMAND_QUEUE_CAPACITY);
  if (cmdQueue.count >= COMMAND_QUEUE_CAPACITY) {
    Serial.println("[QUEUE] enqueueCommand FAILED - queue full");
    return false;
  }
  snprintf(cmdQueue.data[cmdQueue.tail], 16, "%s", cmd);
  cmdQueue.tail = (cmdQueue.tail + 1) % COMMAND_QUEUE_CAPACITY;
  cmdQueue.count++;
  Serial.printf("[QUEUE] enqueueCommand SUCCESS, count after: %d\n", cmdQueue.count);
  return true;
}

bool dequeueCommand(char* outCmd) {
  Serial.printf("[QUEUE] dequeueCommand called, count: %d\n", cmdQueue.count);
  if (cmdQueue.count == 0) {
    Serial.println("[QUEUE] dequeueCommand FAILED - queue empty");
    return false;
  }
  snprintf(outCmd, 16, "%s", cmdQueue.data[cmdQueue.head]);
  snprintf(cmdQueue.currentCmd, 16, "%s", outCmd);
  cmdQueue.head = (cmdQueue.head + 1) % COMMAND_QUEUE_CAPACITY;
  cmdQueue.count--;
  Serial.printf("[QUEUE] dequeueCommand SUCCESS, cmd: %s, count after: %d\n", outCmd, cmdQueue.count);
  return true;
}

void clearCommandQueue() {
  Serial.println("[QUEUE] clearCommandQueue called");
  cmdQueue.head = 0;
  cmdQueue.tail = 0;
  cmdQueue.count = 0;
  memset(cmdQueue.currentCmd, 0, sizeof(cmdQueue.currentCmd));
}

bool isQueueFull() { return cmdQueue.count >= COMMAND_QUEUE_CAPACITY; }
bool isQueueEmpty() { return cmdQueue.count == 0; }
uint8_t getQueueCount() { return cmdQueue.count; }

bool peekQueue(char* outCmd) {
  if (cmdQueue.count == 0) return false;
  snprintf(outCmd, 16, "%s", cmdQueue.data[cmdQueue.head]);
  return true;
}

const char* getCurrentCommand() {
  return cmdQueue.currentCmd;
}

void clearCurrentCommand() {
  memset(cmdQueue.currentCmd, 0, sizeof(cmdQueue.currentCmd));
}