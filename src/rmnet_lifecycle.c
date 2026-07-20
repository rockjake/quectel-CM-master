#include "rmnet_lifecycle.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int rmnet_lifecycle_init(struct rmnet_lifecycle_handle **output,
    uint16_t *error_code, const struct rmnet_lifecycle_ops *ops)
{
    struct rmnet_lifecycle_handle *handle;
    int netlink_fd;
    pid_t pid;

    if (!output)
        return RMNET_LIFECYCLE_INVALID_ARG;
    *output = NULL;
    if (!error_code || !ops)
        return RMNET_LIFECYCLE_INVALID_ARG;

    handle = ops->malloc_fn(sizeof(*handle));
    if (!handle) {
        *error_code = RMNET_LIFECYCLE_ERR_HANDLE;
        return RMNET_LIFECYCLE_LIB_ERR;
    }
    memset(handle, 0, sizeof(*handle));
    handle->netlink_fd = -1;

    pid = ops->getpid_fn();
    if (pid < 1) {
        ops->free_fn(handle);
        *error_code = RMNET_LIFECYCLE_ERR_PROCESS_ID;
        return RMNET_LIFECYCLE_LIB_ERR;
    }

    handle->pid = 0;
    netlink_fd = ops->socket_fn(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE);
    if (netlink_fd < 0) {
        ops->free_fn(handle);
        *error_code = RMNET_LIFECYCLE_ERR_SOCKET;
        return RMNET_LIFECYCLE_LIB_ERR;
    }
    handle->netlink_fd = netlink_fd;

    memset(&handle->src_addr, 0, sizeof(handle->src_addr));
    handle->src_addr.nl_family = AF_NETLINK;
    handle->src_addr.nl_pid = handle->pid;
    if (ops->bind_fn(handle->netlink_fd,
        (struct sockaddr *)&handle->src_addr, sizeof(handle->src_addr)) < 0) {
        ops->close_fn(handle->netlink_fd);
        ops->free_fn(handle);
        *error_code = RMNET_LIFECYCLE_ERR_BIND;
        return RMNET_LIFECYCLE_LIB_ERR;
    }

    memset(&handle->dest_addr, 0, sizeof(handle->dest_addr));
    handle->dest_addr.nl_family = AF_NETLINK;
    handle->dest_addr.nl_pid = 0;
    handle->dest_addr.nl_groups = 0;
    *output = handle;
    return RMNET_LIFECYCLE_SUCCESS;
}

int rmnet_lifecycle_deinit(struct rmnet_lifecycle_handle *handle,
    const struct rmnet_lifecycle_ops *ops)
{
    if (!handle)
        return RMNET_LIFECYCLE_SUCCESS;
    if (!ops)
        return RMNET_LIFECYCLE_INVALID_ARG;
    if (handle->netlink_fd >= 0)
        ops->close_fn(handle->netlink_fd);
    ops->free_fn(handle);
    return RMNET_LIFECYCLE_SUCCESS;
}
