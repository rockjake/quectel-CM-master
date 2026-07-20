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

typedef int (*proxy_peer_getsockopt_fn)(int fd, int level, int option,
    void *value, socklen_t *length, void *arg);
typedef uid_t (*proxy_peer_geteuid_fn)(void *arg);

struct proxy_peer_ops {
    proxy_peer_getsockopt_fn getsockopt_fn;
    proxy_peer_geteuid_fn geteuid_fn;
    void *getsockopt_arg;
    void *geteuid_arg;
};

int proxy_peer_require_same_euid(int fd);
int proxy_peer_require_same_euid_with_ops(int fd,
    const struct proxy_peer_ops *ops);

#endif
