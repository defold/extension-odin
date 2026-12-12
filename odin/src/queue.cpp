#include "queue.h"

struct MessageQueue
{
    dmArray<RpcMessage> m_Messages;
    dmMutex::HMutex m_Mutex;
};

MessageQueue* QueueCreate()
{
    MessageQueue* queue = new MessageQueue;
    queue->m_Mutex = dmMutex::New();
    return queue;
}

void QueueDestroy(MessageQueue* queue)
{
    for (uint32_t i = 0; i < queue->m_Messages.Size(); ++i)
    {
        free(queue->m_Messages[i].m_Json);
    }
    dmMutex::Delete(queue->m_Mutex);
    delete queue;
}

void QueuePush(MessageQueue* queue, uintptr_t generation, const char* json)
{
    RpcMessage message = { generation, strdup(json) };
    DM_MUTEX_SCOPED_LOCK(queue->m_Mutex);
    if (queue->m_Messages.Full())
    {
        queue->m_Messages.OffsetCapacity(8);
    }
    queue->m_Messages.Push(message);
}

void QueueFlush(MessageQueue* queue, void (*handle)(const RpcMessage&))
{
    dmArray<RpcMessage> messages;
    {
        DM_MUTEX_SCOPED_LOCK(queue->m_Mutex);
        messages.Swap(queue->m_Messages);
    }
    for (uint32_t i = 0; i < messages.Size(); ++i)
    {
        handle(messages[i]);
        free(messages[i].m_Json);
    }
}
