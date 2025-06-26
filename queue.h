#ifndef QUEUE_H
#define QUEUE_H

#define QUEUE_MAX_SIZE 100  // or MAX_THREAD_NUM if already defined

typedef struct {
    int data[QUEUE_MAX_SIZE];
    int head;
    int tail;
    int size;
} Queue;

void queue_init(Queue* q);
int queue_is_empty(Queue* q);
int queue_is_full(Queue* q);
int queue_enqueue(Queue* q, int value);
int queue_dequeue(Queue* q);
int queue_remove(Queue* q, int value);  // <-- Add this line
int queue_contains(Queue* q, int value);
int queue_size(Queue* q);

#endif // QUEUE_H
