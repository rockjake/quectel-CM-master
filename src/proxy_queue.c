#include "proxy_queue.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

struct proxy_queue_item {
    struct proxy_queue_item *next;
    unsigned char *data;
    size_t length;
    size_t offset;
    uint64_t enqueued_at;
};

static ssize_t queue_send(int fd, const void *data, size_t length, int flags,
    void *arg)
{
    (void)arg;
    return send(fd, data, length, flags);
}

static void queue_item_free(struct proxy_queue_item *item)
{
    if (item == NULL)
        return;
    free(item->data);
    free(item);
}

int proxy_queue_init(struct proxy_queue *queue, size_t cap)
{
    if (queue == NULL)
        return -PROXY_QUEUE_ERR_INVALID_ARGUMENT;
    if (cap == 0)
        cap = PROXY_QUEUE_DEFAULT_CAP;
    queue->head = NULL;
    queue->tail = NULL;
    queue->cap = cap;
    queue->bytes = 0;
    return 0;
}

void proxy_queue_destroy(struct proxy_queue *queue)
{
    struct proxy_queue_item *item;

    if (queue == NULL)
        return;
    item = queue->head;
    while (item != NULL) {
        struct proxy_queue_item *next = item->next;

        queue_item_free(item);
        item = next;
    }
    queue->head = NULL;
    queue->tail = NULL;
    queue->cap = 0;
    queue->bytes = 0;
}

int proxy_queue_push(struct proxy_queue *queue, const void *data, size_t length,
    uint64_t enqueued_at)
{
    struct proxy_queue_item *item;

    if (queue == NULL || (data == NULL && length != 0))
        return -PROXY_QUEUE_ERR_INVALID_ARGUMENT;
    if (length == 0)
        return 0;
    if (length > queue->cap - queue->bytes)
        return -PROXY_QUEUE_ERR_CAPACITY;
    item = calloc(1, sizeof(*item));
    if (item == NULL)
        return -PROXY_QUEUE_ERR_NOMEM;
    item->data = malloc(length);
    if (item->data == NULL) {
        free(item);
        return -PROXY_QUEUE_ERR_NOMEM;
    }
    memcpy(item->data, data, length);
    item->length = length;
    item->enqueued_at = enqueued_at;
    if (queue->tail == NULL)
        queue->head = item;
    else
        queue->tail->next = item;
    queue->tail = item;
    queue->bytes += length;
    return 0;
}

int proxy_queue_flush_with_send(struct proxy_queue *queue, int fd,
    proxy_queue_send_fn send_fn, void *arg)
{
    if (queue == NULL || send_fn == NULL || fd < 0)
        return -PROXY_QUEUE_ERR_INVALID_ARGUMENT;
    while (queue->head != NULL) {
        struct proxy_queue_item *item = queue->head;
        ssize_t sent = send_fn(fd, item->data + item->offset,
            item->length - item->offset, MSG_NOSIGNAL | MSG_DONTWAIT, arg);

        if (sent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return PROXY_QUEUE_STATUS_BLOCKED;
            if (errno == EINTR)
                continue;
            return -PROXY_QUEUE_ERR_SEND;
        }
        if (sent == 0)
            return -PROXY_QUEUE_ERR_ZERO_SEND;
        if ((size_t)sent > item->length - item->offset)
            return -PROXY_QUEUE_ERR_SEND;
        item->offset += (size_t)sent;
        if (item->offset != item->length)
            continue;
        queue->head = item->next;
        if (queue->head == NULL)
            queue->tail = NULL;
        queue->bytes -= item->length;
        queue_item_free(item);
    }
    return PROXY_QUEUE_STATUS_DRAINED;
}

int proxy_queue_flush(struct proxy_queue *queue, int fd)
{
    return proxy_queue_flush_with_send(queue, fd, queue_send, NULL);
}

size_t proxy_queue_expire(struct proxy_queue *queue, uint64_t now,
    uint64_t max_age)
{
    struct proxy_queue_item **link;
    size_t removed = 0;

    if (queue == NULL)
        return 0;
    link = &queue->head;
    while (*link != NULL) {
        struct proxy_queue_item *item = *link;

        if (now < item->enqueued_at || now - item->enqueued_at < max_age) {
            link = &item->next;
            continue;
        }
        *link = item->next;
        if (queue->tail == item)
            queue->tail = NULL;
        queue->bytes -= item->length;
        removed += item->length;
        queue_item_free(item);
    }
    if (queue->head == NULL)
        queue->tail = NULL;
    else if (queue->tail == NULL) {
        queue->tail = queue->head;
        while (queue->tail->next != NULL)
            queue->tail = queue->tail->next;
    }
    return removed;
}

size_t proxy_queue_bytes(const struct proxy_queue *queue)
{
    return queue == NULL ? 0 : queue->bytes;
}
