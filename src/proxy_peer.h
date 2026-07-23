#ifndef PROXY_PEER_H
#define PROXY_PEER_H

#include <sys/socket.h>
#include <sys/types.h>

enum proxy_peer_error {
    PROXY_PEER_ERR_INVALID_ARGUMENT = 1,
    PROXY_PEER_ERR_GETSOCKOPT = 2,
    PROXY_PEER_ERR_UID_MISMATCH = 3,
    PROXY_PEER_ERR_CREDENTIAL_LENGTH = 4
};

int proxy_peer_require_same_euid(int fd);

#endif
