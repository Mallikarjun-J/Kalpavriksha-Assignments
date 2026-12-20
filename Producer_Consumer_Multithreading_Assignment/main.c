#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_ELEMENTS 100000
#define MAX_PRODUCERS 10
#define MAX_CONSUMERS 10
#define MAX_CAPACITY 1000

// Shared circular buffer
typedef struct
{
    int *data;
    int capacity;
    int front;
    int rear;
    int count;
    int done;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} CircularBuffer;

CircularBuffer buffer;
pthread_mutex_t statsMutex = PTHREAD_MUTEX_INITIALIZER;

int *inputElements;
int totalElements;
int producerCount;
long long totalConsumed = 0;
long long totalSum = 0;

void initializeBuffer(int capacity)
{
    buffer.data = malloc(capacity * sizeof(int));
    buffer.capacity = capacity;
    buffer.front = 0;
    buffer.rear = 0;
    buffer.count = 0;
    buffer.done = 0;

    pthread_mutex_init(&buffer.mutex, NULL);
    pthread_cond_init(&buffer.not_full, NULL);
    pthread_cond_init(&buffer.not_empty, NULL);
}

void insert(int value)
{
    pthread_mutex_lock(&buffer.mutex);

    while (buffer.count == buffer.capacity)
    {
        pthread_cond_wait(&buffer.not_full, &buffer.mutex);
    }

    buffer.data[buffer.rear] = value;
    buffer.rear = (buffer.rear + 1) % buffer.capacity;
    buffer.count++;

    pthread_cond_signal(&buffer.not_empty);
    pthread_mutex_unlock(&buffer.mutex);
}

int removeItem()
{
    pthread_mutex_lock(&buffer.mutex);

    while (buffer.count == 0 && !buffer.done)
    {
        pthread_cond_wait(&buffer.not_empty, &buffer.mutex);
    }

    if (buffer.count == 0 && buffer.done)
    {
        pthread_mutex_unlock(&buffer.mutex);
        return -1;
    }

    int value = buffer.data[buffer.front];
    buffer.front = (buffer.front + 1) % buffer.capacity;
    buffer.count--;

    pthread_cond_signal(&buffer.not_full);
    pthread_mutex_unlock(&buffer.mutex);

    return value;
}

// Producer thread function
void *produce(void *arg)
{
    int *producerId = arg;

    for (int i = *producerId; i < totalElements; i += producerCount)
    {
        insert(inputElements[i]);
    }

    return NULL;
}

// Consumer thread function
void *consume(void *arg)
{
    while (1)
    {
        int value = removeItem();
        if (value == -1)
        {
            break;
        }

        pthread_mutex_lock(&statsMutex);
        totalConsumed++;
        totalSum += value;
        pthread_mutex_unlock(&statsMutex);
    }

    return NULL;
}

// Free buffer memory and mutexes
void destroyBuffer()
{
    pthread_cond_destroy(&buffer.not_full);
    pthread_cond_destroy(&buffer.not_empty);
    pthread_mutex_destroy(&buffer.mutex);
    free(buffer.data);
}

int main()
{
    int consumerCount;
    int bufferCapacity;

    if (scanf("%d %d %d %d", &totalElements, &producerCount, &consumerCount, &bufferCapacity) != 4)
    {
        printf("Invalid input.\n");
        return 1;
    }

    if (totalElements < 1 || totalElements > MAX_ELEMENTS || producerCount < 1 || producerCount > MAX_PRODUCERS || consumerCount < 1 || consumerCount > MAX_CONSUMERS || bufferCapacity < 1 || bufferCapacity > MAX_CAPACITY)
    {
        printf("Input out of range.\n");
        return 1;
    }

    inputElements = malloc(totalElements * sizeof(int));
    for (int i = 0; i < totalElements; i++)
    {
        if (scanf("%d", &inputElements[i]) != 1 || inputElements[i] <= 0)
        {
            printf("All elements must be positive integers.\n");
            free(inputElements);
            return 1;
        }
    }

    initializeBuffer(bufferCapacity);

    pthread_t producerThreads[MAX_PRODUCERS];
    pthread_t consumerThreads[MAX_CONSUMERS];
    int producerIds[MAX_PRODUCERS];

    for (int i = 0; i < producerCount; i++)
    {
        producerIds[i] = i;
        pthread_create(&producerThreads[i], NULL, produce, &producerIds[i]);
    }

    for (int i = 0; i < consumerCount; i++)
    {
        pthread_create(&consumerThreads[i], NULL, consume, NULL);
    }

    for (int i = 0; i < producerCount; i++)
    {
        pthread_join(producerThreads[i], NULL);
    }

    // Wake waiting consumers once all producers finish
    pthread_mutex_lock(&buffer.mutex);
    buffer.done = 1;
    pthread_cond_broadcast(&buffer.not_empty);
    pthread_mutex_unlock(&buffer.mutex);

    for (int i = 0; i < consumerCount; i++)
    {
        pthread_join(consumerThreads[i], NULL);
    }

    printf("Total elements consumed: %lld\n", totalConsumed);
    printf("Sum of elements: %lld\n", totalSum);

    destroyBuffer();
    pthread_mutex_destroy(&statsMutex);
    free(inputElements);

    return 0;
}