#include <pthread.h>
#include <stdlib.h>

#include "freertos/semphr.h"

typedef struct {
    pthread_mutex_t mutex;
} host_mutex_t;

SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    host_mutex_t *mutex = malloc(sizeof(host_mutex_t));

    if (mutex == NULL) {
        return NULL;
    }

    if (pthread_mutex_init(&mutex->mutex, NULL) != 0) {
        free(mutex);
        return NULL;
    }

    return mutex;
}

BaseType_t xSemaphoreTake(
    SemaphoreHandle_t handle,
    TickType_t timeout
)
{
    (void)timeout;

    if (handle == NULL) {
        return pdFALSE;
    }

    host_mutex_t *mutex = handle;

    return pthread_mutex_lock(&mutex->mutex) == 0
        ? pdTRUE
        : pdFALSE;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t handle)
{
    if (handle == NULL) {
        return pdFALSE;
    }

    host_mutex_t *mutex = handle;

    return pthread_mutex_unlock(&mutex->mutex) == 0
        ? pdTRUE
        : pdFALSE;
}

void vSemaphoreDelete(SemaphoreHandle_t handle)
{
    if (handle == NULL) {
        return;
    }

    host_mutex_t *mutex = handle;

    pthread_mutex_destroy(&mutex->mutex);
    free(mutex);
}