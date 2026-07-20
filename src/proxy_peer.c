#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "proxy_peer.h"

#include <errno.h>
#include <unistd.h>

#if !defined(__linux__)
#error "proxy_peer requires Linux SO_PEERCRED"
#endif

int proxy_peer_require_same_euid(int fd)
{
    struct ucred credential;
    socklen_t length = sizeof(credential);

    if (fd < 0)
        return -PROXY_PEER_ERR_INVALID_ARGUMENT;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credential, &length) < 0)
        return -PROXY_PEER_ERR_GETSOCKOPT;
    if (length != sizeof(credential))
        return -PROXY_PEER_ERR_CREDENTIAL_LENGTH;
    if (credential.uid != geteuid())
        return -PROXY_PEER_ERR_UID_MISMATCH;
    return 0;
}
