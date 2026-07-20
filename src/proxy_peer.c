#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "proxy_peer.h"

#include <errno.h>
#include <unistd.h>

#if !defined(__linux__)
#error "proxy_peer requires Linux SO_PEERCRED"
#endif

static int default_getsockopt(int fd, int level, int option, void *value,
    socklen_t *length, void *arg)
{
    (void)arg;
    return getsockopt(fd, level, option, value, length);
}

static uid_t default_geteuid(void *arg)
{
    (void)arg;
    return geteuid();
}

int proxy_peer_require_same_euid_with_ops(int fd,
    const struct proxy_peer_ops *ops)
{
    struct ucred credential;
    socklen_t length = sizeof(credential);
    struct proxy_peer_ops defaults = {
        default_getsockopt,
        default_geteuid,
        NULL,
        NULL
    };

    if (fd < 0)
        return -PROXY_PEER_ERR_INVALID_ARGUMENT;
    if (ops == NULL)
        ops = &defaults;
    if (ops->getsockopt_fn == NULL || ops->geteuid_fn == NULL)
        return -PROXY_PEER_ERR_INVALID_ARGUMENT;
    if (ops->getsockopt_fn(fd, SOL_SOCKET, SO_PEERCRED, &credential,
        &length, ops->getsockopt_arg) < 0)
        return -PROXY_PEER_ERR_GETSOCKOPT;
    if (length != sizeof(credential))
        return -PROXY_PEER_ERR_CREDENTIAL_LENGTH;
    if (credential.uid != ops->geteuid_fn(ops->geteuid_arg))
        return -PROXY_PEER_ERR_UID_MISMATCH;
    return 0;
}

int proxy_peer_require_same_euid(int fd)
{
    return proxy_peer_require_same_euid_with_ops(fd, NULL);
}
