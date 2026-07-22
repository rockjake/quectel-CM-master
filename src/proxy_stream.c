#include "proxy_stream.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    QMI_HEADER_SIZE = 6,
    MBIM_HEADER_SIZE = 12
};

static uint16_t read_le16(const unsigned char *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static uint32_t read_le32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
        ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static int stream_frame(struct proxy_stream *stream, size_t length,
    proxy_stream_frame_fn frame_fn, void *arg)
{
    if (frame_fn(stream->data, length, arg) != 0)
        return -PROXY_STREAM_ERR_CALLBACK;
    if (length < stream->used)
        memmove(stream->data, stream->data + length, stream->used - length);
    stream->used -= length;
    return 0;
}

static int stream_parse_binary(struct proxy_stream *stream,
    proxy_stream_frame_fn frame_fn, void *arg)
{
    size_t header_size;
    size_t frame_length;

    header_size = stream->kind == PROXY_STREAM_QMI ? QMI_HEADER_SIZE :
        MBIM_HEADER_SIZE;
    if (stream->used < (stream->kind == PROXY_STREAM_QMI ? 3 : 8))
        return 0;
    if (stream->kind == PROXY_STREAM_QMI) {
        frame_length = (size_t)read_le16(stream->data + 1) + 1;
    } else {
        frame_length = (size_t)read_le32(stream->data + 4);
    }
    if (frame_length < header_size)
        return -PROXY_STREAM_ERR_MALFORMED;
    if (frame_length > stream->cap)
        return -PROXY_STREAM_ERR_OVERSIZE;
    if (stream->used < frame_length)
        return stream->used == stream->cap ? -PROXY_STREAM_ERR_OVERSIZE : 0;
    return stream_frame(stream, frame_length, frame_fn, arg);
}

static int stream_feed_binary(struct proxy_stream *stream,
    const unsigned char *data, size_t length, proxy_stream_frame_fn frame_fn,
    void *arg)
{
    size_t offset = 0;
    int result;

    while (offset < length) {
        size_t available = stream->cap - stream->used;
        size_t copied = length - offset;

        if (available == 0) {
            result = stream_parse_binary(stream, frame_fn, arg);
            if (result != 0)
                return result;
            if (stream->used == stream->cap)
                return -PROXY_STREAM_ERR_OVERSIZE;
            available = stream->cap - stream->used;
        }
        if (copied > available)
            copied = available;
        memcpy(stream->data + stream->used, data + offset, copied);
        stream->used += copied;
        offset += copied;
        do {
            size_t before = stream->used;

            result = stream_parse_binary(stream, frame_fn, arg);
            if (result != 0)
                return result;
            if (stream->used == before)
                break;
        } while (stream->used != 0);
    }
    return 0;
}

static int stream_feed_at(struct proxy_stream *stream, const unsigned char *data,
    size_t length, proxy_stream_frame_fn frame_fn, void *arg)
{
    size_t index;

    for (index = 0; index < length; index++) {
        if (data[index] == '\r' || data[index] == '\n' || data[index] == '\0') {
            if (stream->used != 0) {
                int result = stream_frame(stream, stream->used, frame_fn, arg);

                if (result != 0)
                    return result;
            }
            continue;
        }
        if (stream->used == stream->cap)
            return -PROXY_STREAM_ERR_OVERSIZE;
        stream->data[stream->used++] = data[index];
    }
    return 0;
}

int proxy_stream_init(struct proxy_stream *stream, enum proxy_stream_kind kind,
    size_t cap)
{
    size_t minimum;

    if (stream == NULL)
        return -PROXY_STREAM_ERR_INVALID_ARGUMENT;
    minimum = kind == PROXY_STREAM_QMI ? QMI_HEADER_SIZE :
        kind == PROXY_STREAM_MBIM ? MBIM_HEADER_SIZE : 1;
    if ((kind != PROXY_STREAM_QMI && kind != PROXY_STREAM_MBIM &&
        kind != PROXY_STREAM_AT) || cap < minimum)
        return -PROXY_STREAM_ERR_INVALID_ARGUMENT;
    stream->data = malloc(cap);
    if (stream->data == NULL)
        return -PROXY_STREAM_ERR_NOMEM;
    stream->kind = kind;
    stream->cap = cap;
    stream->used = 0;
    return 0;
}

void proxy_stream_destroy(struct proxy_stream *stream)
{
    if (stream == NULL)
        return;
    free(stream->data);
    stream->data = NULL;
    stream->cap = 0;
    stream->used = 0;
}

int proxy_stream_feed(struct proxy_stream *stream, const void *data, size_t length,
    proxy_stream_frame_fn frame_fn, void *arg)
{
    if (stream == NULL || frame_fn == NULL || (data == NULL && length != 0) ||
        stream->data == NULL)
        return -PROXY_STREAM_ERR_INVALID_ARGUMENT;
    if (length == 0)
        return 0;
    if (stream->kind == PROXY_STREAM_AT)
        return stream_feed_at(stream, data, length, frame_fn, arg);
    return stream_feed_binary(stream, data, length, frame_fn, arg);
}
