#include "queue.h"
#include <signal.h>

void queue_init(Queue* q) {
    q->head = 0;
    q->tail = 0;
    q->size = 0;
}

int queue_is_empty(Queue* q) {
    return q->size == 0;
}

int queue_is_full(Queue* q) {
    return q->size == QUEUE_MAX_SIZE;
}

int queue_enqueue(Queue* q, int value) {
    if (queue_is_full(q)) return -1;
    q->data[q->tail] = value;
    q->tail = (q->tail + 1) % QUEUE_MAX_SIZE;
    q->size++;
    return 0;
}

int queue_dequeue(Queue* q) {
    if (queue_is_empty(q)) return -1;
    int value = q->data[q->head];
    q->head = (q->head + 1) % QUEUE_MAX_SIZE;
    q->size--;
    return value;
}
int queue_remove(Queue* q, int value) {
    if (queue_is_empty(q)) return -1;

    int removed = 0;
    int original_size = q->size;
    int new_tail = q->head;

    for (int i = 0; i < original_size; i++) {
        int idx = (q->head + i) % QUEUE_MAX_SIZE;
        if (!removed && q->data[idx] == value) {
            removed = 1;
            q->size--; // reduce size since we skip enqueueing this value
            continue; // skip copying this value
        }
        q->data[new_tail] = q->data[idx];
        new_tail = (new_tail + 1) % QUEUE_MAX_SIZE;
    }

    q->tail = new_tail;
    return removed ? 0 : -1;
}
int queue_contains(Queue* q, int value) {
    if (queue_is_empty(q)) {
        return 0;
    }

    int index = q->head;
    for (int i = 0; i < q->size; i++) {
        if (q->data[index] == value) {
            return 1;  // Found
        }
        index = (index + 1) % QUEUE_MAX_SIZE;
    }

    return 0;  // Not found
}
int queue_size(Queue* q) {
    return q->size;
}

