#ifndef RMNET_LIFECYCLE_H
#define RMNET_LIFECYCLE_H

#include <linux/netlink.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/types.h>

#define RMNET_LIFECYCLE_SUCCESS 0
#define RMNET_LIFECYCLE_LIB_ERR 1
#define RMNET_LIFECYCLE_INVALID_ARG 3
#define RMNET_LIFECYCLE_ERR_PROCESS_ID 5
#define RMNET_LIFECYCLE_ERR_SOCKET 6
#define RMNET_LIFECYCLE_ERR_BIND 7
#define RMNET_LIFECYCLE_ERR_HANDLE 9

struct rmnet_lifecycle_ops {
    void *(*malloc_fn)(size_t);
    void (*free_fn)(void *);
    pid_t (*getpid_fn)(void);
    int (*socket_fn)(int, int, int);
    int (*bind_fn)(int, const struct sockaddr *, socklen_t);
    int (*close_fn)(int);
};

struct rmnet_lifecycle_handle {
    uint32_t pid;
    uint32_t transaction_id;
    int netlink_fd;
    struct sockaddr_nl src_addr;
    struct sockaddr_nl dest_addr;
};

int rmnet_lifecycle_init(struct rmnet_lifecycle_handle **output,
    uint16_t *error_code, const struct rmnet_lifecycle_ops *ops);
int rmnet_lifecycle_deinit(struct rmnet_lifecycle_handle *handle,
    const struct rmnet_lifecycle_ops *ops);

#endif
