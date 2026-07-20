#ifndef PROXY_QUEUE_H
#define PROXY_QUEUE_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define PROXY_QUEUE_DEFAULT_CAP (64U * 1024U)

enum proxy_queue_error {
    PROXY_QUEUE_ERR_INVALID_ARGUMENT = 1,
    PROXY_QUEUE_ERR_NOMEM = 2,
    PROXY_QUEUE_ERR_CAPACITY = 3,
    PROXY_QUEUE_ERR_SEND = 4,
    PROXY_QUEUE_ERR_ZERO_SEND = 5
};

enum proxy_queue_status {
    PROXY_QUEUE_STATUS_EMPTY = 0,
    PROXY_QUEUE_STATUS_DRAINED = 1,
    PROXY_QUEUE_STATUS_BLOCKED = 2
};

typedef ssize_t (*proxy_queue_send_fn)(int fd, const void *data, size_t length,
    int flags, void *arg);

struct proxy_queue_item;

struct proxy_queue {
    struct proxy_queue_item *head;
    struct proxy_queue_item *tail;
    size_t cap;
    size_t bytes;
};

int proxy_queue_init(struct proxy_queue *queue, size_t cap);
void proxy_queue_destroy(struct proxy_queue *queue);
int proxy_queue_push(struct proxy_queue *queue, const void *data, size_t length,
    uint64_t enqueued_at);
int proxy_queue_flush(struct proxy_queue *queue, int fd);
int proxy_queue_flush_with_send(struct proxy_queue *queue, int fd,
    proxy_queue_send_fn send_fn, void *arg);
size_t proxy_queue_expire(struct proxy_queue *queue, uint64_t now,
    uint64_t max_age);
size_t proxy_queue_bytes(const struct proxy_queue *queue);

#endif
