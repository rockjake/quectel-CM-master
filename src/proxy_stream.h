#ifndef PROXY_STREAM_H
#define PROXY_STREAM_H

#include <stddef.h>

enum proxy_stream_kind {
    PROXY_STREAM_QMI = 1,
    PROXY_STREAM_MBIM = 2,
    PROXY_STREAM_AT = 3
};

enum proxy_stream_error {
    PROXY_STREAM_ERR_INVALID_ARGUMENT = 1,
    PROXY_STREAM_ERR_NOMEM = 2,
    PROXY_STREAM_ERR_MALFORMED = 3,
    PROXY_STREAM_ERR_OVERSIZE = 4,
    PROXY_STREAM_ERR_CALLBACK = 5
};

typedef int (*proxy_stream_frame_fn)(const unsigned char *data, size_t length,
    void *arg);

struct proxy_stream {
    enum proxy_stream_kind kind;
    size_t cap;
    size_t used;
    unsigned char *data;
};

int proxy_stream_init(struct proxy_stream *stream, enum proxy_stream_kind kind,
    size_t cap);
void proxy_stream_destroy(struct proxy_stream *stream);
int proxy_stream_feed(struct proxy_stream *stream, const void *data, size_t length,
    proxy_stream_frame_fn frame_fn, void *arg);

#endif
