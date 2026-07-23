#include "proxy_stream.h"

#include <assert.h>
#include <stddef.h>

struct frames {
    size_t count;
    size_t lengths[4];
};

static int record_frame(const unsigned char *data, size_t length, void *arg)
{
    struct frames *frames = arg;

    assert(data != NULL);
    assert(frames->count < sizeof(frames->lengths) / sizeof(frames->lengths[0]));
    frames->lengths[frames->count++] = length;
    return 0;
}

static void test_qmi_split_and_coalesced(void)
{
    static const unsigned char messages[] = {
        1, 5, 0, 0, 0, 0,
        1, 7, 0, 0, 0, 0, 0, 0
    };
    struct proxy_stream stream;
    struct frames frames = {0};

    assert(proxy_stream_init(&stream, PROXY_STREAM_QMI, 32) == 0);
    assert(proxy_stream_feed(&stream, messages, 2, record_frame, &frames) == 0);
    assert(frames.count == 0);
    assert(proxy_stream_feed(&stream, messages + 2, sizeof(messages) - 2,
        record_frame, &frames) == 0);
    assert(frames.count == 2);
    assert(frames.lengths[0] == 6);
    assert(frames.lengths[1] == 8);
    proxy_stream_destroy(&stream);
}

static void test_mbim_split_and_coalesced(void)
{
    static const unsigned char messages[24] = {
        1, 0, 0, 0, 12, 0, 0, 0, 1, 0, 0, 0,
        2, 0, 0, 0, 12, 0, 0, 0, 2, 0, 0, 0
    };
    struct proxy_stream stream;
    struct frames frames = {0};

    assert(proxy_stream_init(&stream, PROXY_STREAM_MBIM, 32) == 0);
    assert(proxy_stream_feed(&stream, messages, 7, record_frame, &frames) == 0);
    assert(frames.count == 0);
    assert(proxy_stream_feed(&stream, messages + 7, sizeof(messages) - 7,
        record_frame, &frames) == 0);
    assert(frames.count == 2);
    assert(frames.lengths[0] == 12);
    assert(frames.lengths[1] == 12);
    proxy_stream_destroy(&stream);
}

static void test_malformed_length(void)
{
    static const unsigned char message[] = {1, 0, 0};
    struct proxy_stream stream;
    struct frames frames = {0};

    assert(proxy_stream_init(&stream, PROXY_STREAM_QMI, 32) == 0);
    assert(proxy_stream_feed(&stream, message, sizeof(message), record_frame,
        &frames) == -PROXY_STREAM_ERR_MALFORMED);
    proxy_stream_destroy(&stream);
}

int main(void)
{
    test_qmi_split_and_coalesced();
    test_mbim_split_and_coalesced();
    test_malformed_length();
    return 0;
}
