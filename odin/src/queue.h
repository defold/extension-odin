#pragma once

#include <dmsdk/sdk.h>

struct RpcMessage
{
    uintptr_t m_Generation;
    char* m_Json;
};

struct MessageQueue;
MessageQueue* QueueCreate();
void QueueDestroy(MessageQueue* queue);
void QueuePush(MessageQueue* queue, uintptr_t generation, const char* json);
void QueueFlush(MessageQueue* queue, void (*handle)(const RpcMessage&));
