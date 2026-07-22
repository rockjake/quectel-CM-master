/*
    Copyright 2025 Quectel Wireless Solutions Co.,Ltd

    Quectel hereby grants customers of Quectel a license to use, modify,
    distribute and publish the Software in binary form provided that
    customers shall have no right to reverse engineer, reverse assemble,
    decompile or reduce to source code form any portion of the Software. 
    Under no circumstances may customers modify, demonstrate, use, deliver 
    or disclose any portion of the Software in source code form.
*/

#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <fcntl.h>
#include <stddef.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <getopt.h>
#include <poll.h>
#include <sys/time.h>
#include <endian.h>
#include <time.h>
#include <sys/types.h>
#include <limits.h>
#include <inttypes.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <fcntl.h>
#include <pthread.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#include <linux/un.h>
#include <linux/if.h>
#include <dirent.h>
#include <signal.h>
#include <endian.h>
#include <inttypes.h>

#include "qlist.h"
#include "QMIThread.h"
#include "atchannel.h"
#include "at_tok.h"
#include "proxy_peer.h"
#include "proxy_queue.h"
#include "proxy_stream.h"

#define dprintf(fmt, args...) do { fprintf(stdout, "%s " fmt, get_time(), ##args); } while(0);
#define SYSCHECK(c) do{if((c)<0) {dprintf("%s %d error: '%s' (code: %d)\n", __func__, __LINE__, strerror(errno), errno); return -1;}}while(0)
#define cfmakenoblock(fd) do{fcntl(fd, F_SETFL, fcntl(fd,F_GETFL) | O_NONBLOCK);}while(0)

#define safe_free(__x) do { if (__x) { free((void *)__x); __x = NULL;}} while(0)
#define safe_at_response_free(__x) { if (__x) { at_response_free(__x); __x = NULL;}}

#define at_response_error(err, p_response) \
    (err \
    || p_response == NULL \
    || p_response->finalResponse == NULL \
    || p_response->success == 0)

typedef struct {
    struct qlistnode qnode;
    int ClientFd;
    unsigned AccessTime;
    int Closing;
    struct proxy_stream input;
    struct proxy_queue output;
} ATC_PROXY_CONNECTION;

#define ATC_STREAM_CAP 4095U
#define ATC_QUEUE_MAX_AGE_MS 5000U
#define ATC_PROXY_MAX_CLIENTS 64U

static int atc_proxy_quit = 0;
static pthread_t thread_id = 0;
static int atc_dev_fd = -1;
static int atc_proxy_server_fd = -1;
static struct qlistnode atc_proxy_connection;
static pthread_mutex_t atc_proxy_connection_mutex = PTHREAD_MUTEX_INITIALIZER;
static int verbose_debug = 0;
static int modem_reset_flag = 0;
static uint8_t atc_buf[4096];
static int asr_style_atc =  0;
extern int asprintf(char **s, const char *fmt, ...);
static ATC_PROXY_CONNECTION *current_client_fd = NULL;
static void cleanup_atc_connection(int clientfd);
static void dump_atc(uint8_t *pATC, int fd, int size, const char flag);

static int dispatch_at_command(const unsigned char *data, size_t length, void *arg)
{
    ATC_PROXY_CONNECTION *connection = arg;
    char command[ATC_STREAM_CAP + 1];

    if (length > ATC_STREAM_CAP)
        return -1;
    memcpy(command, data, length);
    command[length] = '\0';
    dump_atc((uint8_t *)command, connection->ClientFd, (int)length, 'r');

    pthread_mutex_lock(&atc_proxy_connection_mutex);
    current_client_fd = connection;
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
    at_send_command(command, NULL);
    pthread_mutex_lock(&atc_proxy_connection_mutex);
    if (current_client_fd == connection)
        current_client_fd = NULL;
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
    return 0;
}

static void dump_atc(uint8_t *pATC, int fd,int size, const char flag)
{
    if (verbose_debug) {
        printf("%c %d:\n", flag, fd);
        if (flag == 'r' && (strStartsWith((const char *)pATC, "AT+CPIN")
            || strStartsWith((const char *)pATC, "AT+QICSGP")
            || strStartsWith((const char *)pATC, "AT+CGAUTH")
            || strStartsWith((const char *)pATC, "AT+QCPDPP")))
            printf("[redacted]\n");
        else
            printf("%.*s\n", size, pATC);
    }
}

static uint64_t monotonic_msec(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U;
}

static void onUnsolicited (const char *s, const char *sms_pdu)
{
    struct qlistnode *con_node;
    char *buf;
    size_t s_len = 0;
    size_t sms_pdu_len = 0;
    size_t len = 0;
    size_t offset = 0;

    if (s != NULL) {
        s_len = strlen(s);
        if (s_len > (size_t)INT_MAX - 2)
            return;
        len = s_len + 2;
    }

    if (sms_pdu != NULL) {
        sms_pdu_len = strlen(sms_pdu);
        if (len > (size_t)INT_MAX - 2 ||
            sms_pdu_len > (size_t)INT_MAX - len - 2)
            return;
        len += sms_pdu_len + 2;
    }

    if (len == 0)
        return;

    buf = malloc(len);
    if (buf == NULL)
        return;

    if (s != NULL) {
        memcpy(buf + offset, s, s_len);
        offset += s_len;
        memcpy(buf + offset, "\r\n", 2);
        offset += 2;
    }

    if (sms_pdu != NULL) {
        memcpy(buf + offset, sms_pdu, sms_pdu_len);
        offset += sms_pdu_len;
        memcpy(buf + offset, "\r\n", 2);
        offset += 2;
    }

    pthread_mutex_lock(&atc_proxy_connection_mutex);
    if (current_client_fd != NULL) {
        if (proxy_queue_push(&current_client_fd->output, buf, offset,
            monotonic_msec()) != 0)
            current_client_fd->Closing = 1;
    } else {
        qlist_for_each(con_node, &atc_proxy_connection) {
            ATC_PROXY_CONNECTION *atc_con = qnode_to_item(con_node, ATC_PROXY_CONNECTION, qnode);
            if (proxy_queue_push(&atc_con->output, buf, offset,
                monotonic_msec()) != 0)
                atc_con->Closing = 1;
        }
    }
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
    free(buf);
}

static void onTimeout(void) {
    dprintf("%s", __func__);
    //TODO
}

static void onClose(void) {
    dprintf("%s", __func__);
}

static int create_local_server(const char *name) {
    int sockfd = -1;
    int reuse_addr = 1;
    struct sockaddr_un sockaddr;
    socklen_t alen;

    /*Create server socket*/
    SYSCHECK(sockfd = socket(AF_LOCAL, SOCK_STREAM, 0));

    memset(&sockaddr, 0, sizeof(sockaddr));
    sockaddr.sun_family = AF_LOCAL;
    sockaddr.sun_path[0] = 0;
    memcpy(sockaddr.sun_path + 1, name, strlen(name) );

    alen = strlen(name) + offsetof(struct sockaddr_un, sun_path) + 1;
    SYSCHECK(setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse_addr,sizeof(reuse_addr)));
    if(bind(sockfd, (struct sockaddr *)&sockaddr, alen) < 0) {
        close(sockfd);
        dprintf("bind %s errno: %d (%s)\n", name, errno, strerror(errno));
        return -1;
    }

    dprintf("local server: %s sockfd = %d\n", name, sockfd);
    cfmakenoblock(sockfd);
    listen(sockfd, 1);    

    return sockfd;
}

static void accept_atc_connection(int serverfd) {
    int clientfd = -1;
    int flags;
    unsigned client_count = 0;
    unsigned char addr[128];
    socklen_t alen = sizeof(addr);
    struct qlistnode *con_node;
    ATC_PROXY_CONNECTION *atc_con;

    clientfd = accept(serverfd, (struct sockaddr *)addr, &alen);
    if (clientfd < 0) {
        dprintf("accept failed: %s\n", strerror(errno));
        return;
    }

    pthread_mutex_lock(&atc_proxy_connection_mutex);
    qlist_for_each(con_node, &atc_proxy_connection)
        client_count++;
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
    if (client_count >= ATC_PROXY_MAX_CLIENTS) {
        dprintf("reject client(%d): connection limit reached\n", clientfd);
        close(clientfd);
        return;
    }

    if (proxy_peer_require_same_euid(clientfd) != 0) {
        dprintf("reject client(%d): peer credential mismatch\n", clientfd);
        close(clientfd);
        return;
    }

    atc_con = (ATC_PROXY_CONNECTION *)calloc(1, sizeof(ATC_PROXY_CONNECTION));
    if (!atc_con) {
        close(clientfd);
        return;
    }

    flags = fcntl(clientfd, F_GETFL);
    if (flags < 0 || fcntl(clientfd, F_SETFL, flags | O_NONBLOCK) < 0) {
        dprintf("fcntl set client(%d) NONBLOCK attribute failed: %s\n", clientfd, strerror(errno));
        free(atc_con);
        close(clientfd);
        return;
    }

    qlist_init(&atc_con->qnode);
    if (proxy_stream_init(&atc_con->input, PROXY_STREAM_AT, ATC_STREAM_CAP) != 0
        || proxy_queue_init(&atc_con->output, PROXY_QUEUE_DEFAULT_CAP) != 0) {
        proxy_stream_destroy(&atc_con->input);
        free(atc_con);
        close(clientfd);
        return;
    }
    atc_con->ClientFd= clientfd;
    atc_con->AccessTime = 0;
    atc_con->Closing = 0;
    dprintf("+++ ClientFd=%d\n", atc_con->ClientFd);
    pthread_mutex_lock(&atc_proxy_connection_mutex);
    qlist_add_tail(&atc_proxy_connection, &atc_con->qnode);
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
}

static void cleanup_atc_connection(int clientfd) {
    struct qlistnode *con_node;
    ATC_PROXY_CONNECTION *removed = NULL;
    
    pthread_mutex_lock(&atc_proxy_connection_mutex);
    qlist_for_each(con_node, &atc_proxy_connection) {
        ATC_PROXY_CONNECTION *atc_con = qnode_to_item(con_node, ATC_PROXY_CONNECTION, qnode);
        if (atc_con->ClientFd == clientfd) {
            dprintf("--- ClientFd=%d\n", atc_con->ClientFd);    
            qlist_remove(&atc_con->qnode);
            if (current_client_fd == atc_con)
                current_client_fd = NULL;
            removed = atc_con;
            break;
        }
    }
    pthread_mutex_unlock(&atc_proxy_connection_mutex);
    if (removed != NULL) {
        close(removed->ClientFd);
        proxy_stream_destroy(&removed->input);
        proxy_queue_destroy(&removed->output);
        free(removed);
    }
}

static int atc_proxy_init(void) {
    int err;
    char *cmd = NULL;
    ATResponse *p_response = NULL;

    err = at_handshake();
    if (err) {
        dprintf("handshake fail, TODO ... ");
        goto exit;
    }
	
    at_send_command_singleline("AT+QCFG=\"usbnet\"", "+QCFG:", NULL);
    at_send_command_multiline("AT+QNETDEVCTL=?", "+QNETDEVCTL:", NULL);
    at_send_command("AT+CGREG=2", NULL); //GPRS Network Registration Status
    at_send_command("AT+CEREG=2", NULL); //EPS Network Registration Status
    at_send_command("AT+C5GREG=2", NULL); //5GS Network Registration Status

    err = at_send_command_singleline("AT+QNETDEVSTATUS=?", "+QNETDEVSTATUS:", &p_response);
    if (at_response_error(err, p_response))
        asr_style_atc = 1; //EC200T/EC100Y do not support this AT, but RG801/RG500U support 
	
    safe_at_response_free(p_response);

    err = at_send_command_singleline("AT+QCFG=\"NAT\"", "+QCFG:", &p_response);
    if (!at_response_error(err, p_response)) {
        int old_nat, new_nat = asr_style_atc ? 1 : 0;

        err = at_tok_scanf(p_response->p_intermediates->line, "%s%d", NULL, &old_nat);
        if (err == 2 && old_nat != new_nat) {
            safe_at_response_free(p_response);
            if (asprintf(&cmd, "AT+QCFG=\"NAT\",%d", new_nat) < 0) {
                err = -1;
                goto exit;
            }
            err = at_send_command(cmd, &p_response);
            safe_free(cmd);
            if (!at_response_error(err, p_response)) {
                err = at_send_command("at+cfun=1,1",NULL);
            }
            safe_at_response_free(p_response);
        }
        err = 0;
    }
    safe_at_response_free(p_response);

exit:
    return err;
}

static void atc_start_server(const char* servername) {
    atc_proxy_server_fd = create_local_server(servername);
    dprintf("atc_proxy_server_fd = %d\n", atc_proxy_server_fd);
    if (atc_proxy_server_fd == -1) {
        dprintf("Failed to create %s, errno: %d (%s)\n", servername, errno, strerror(errno));
    }
}

static void atc_close_server(const char* servername) {
    if (atc_proxy_server_fd != -1) {
        dprintf("%s %s close server\n", __func__, servername);
        close(atc_proxy_server_fd);
        atc_proxy_server_fd = -1;
    }
}

static void *atc_proxy_loop(void *param)
{
    uint8_t *pATC = atc_buf;
    struct qlistnode *con_node;
    ATC_PROXY_CONNECTION *atc_con;

    (void)param;
    dprintf("%s enter thread_id %p\n", __func__, (void *)pthread_self());

    while (atc_dev_fd > 0 && atc_proxy_quit == 0) {
        struct pollfd pollfds[2+ATC_PROXY_MAX_CLIENTS];
        int ne, ret, nevents = 0;
        ssize_t nreads;

        pollfds[nevents].fd = atc_dev_fd;
        pollfds[nevents].events = POLLIN;
        pollfds[nevents].revents= 0;
        nevents++;
        
        if (atc_proxy_server_fd > 0) {
            pollfds[nevents].fd = atc_proxy_server_fd;
            pollfds[nevents].events = POLLIN;
            pollfds[nevents].revents= 0;
            nevents++;
        }

        pthread_mutex_lock(&atc_proxy_connection_mutex);
        qlist_for_each(con_node, &atc_proxy_connection) {
            atc_con = qnode_to_item(con_node, ATC_PROXY_CONNECTION, qnode);
            
            pollfds[nevents].fd = atc_con->ClientFd;
            pollfds[nevents].events = POLLIN;
            if (atc_con->Closing || proxy_queue_bytes(&atc_con->output) != 0)
                pollfds[nevents].events |= POLLOUT;
            pollfds[nevents].revents= 0;
            nevents++;

            if (nevents == (sizeof(pollfds)/sizeof(pollfds[0])))
                break;
        }
        pthread_mutex_unlock(&atc_proxy_connection_mutex);

        do {
            ret = poll(pollfds, nevents, 200);
         } while (ret == -1 && errno == EINTR && atc_proxy_quit == 0);
         
        if (ret < 0) {
            dprintf("%s poll=%d, errno: %d (%s)\n", __func__, ret, errno, strerror(errno));
            goto atc_proxy_loop_exit;
        }

        for (ne = 0; ne < nevents; ne++) {
            int fd = pollfds[ne].fd;
            short revents = pollfds[ne].revents;

            if (fd != atc_dev_fd && fd != atc_proxy_server_fd &&
                (revents & POLLOUT)) {
                int flush_result = PROXY_QUEUE_STATUS_EMPTY;
                int should_close = 0;

                pthread_mutex_lock(&atc_proxy_connection_mutex);
                qlist_for_each(con_node, &atc_proxy_connection) {
                    atc_con = qnode_to_item(con_node, ATC_PROXY_CONNECTION, qnode);
                    if (atc_con->ClientFd == fd) {
                        if (atc_con->Closing || proxy_queue_expire(&atc_con->output,
                            monotonic_msec(), ATC_QUEUE_MAX_AGE_MS) != 0)
                            should_close = 1;
                        else
                            flush_result = proxy_queue_flush(&atc_con->output, fd);
                        break;
                    }
                }
                pthread_mutex_unlock(&atc_proxy_connection_mutex);
                if (should_close || flush_result < 0) {
                    cleanup_atc_connection(fd);
                    continue;
                }
            }

            if (revents & (POLLERR | POLLHUP | POLLNVAL)) {
                dprintf("%s poll fd = %d, revents = %04x\n", __func__, fd, revents);
                if (fd == atc_dev_fd) {
                    goto atc_proxy_loop_exit;
                } else if(fd == atc_proxy_server_fd) {
                
                } else {
                    cleanup_atc_connection(fd);
                }
                continue;
            }

            if (!(pollfds[ne].revents & POLLIN)) {
                continue;
            }

            if (fd == atc_proxy_server_fd) {
                accept_atc_connection(fd);
            }
            else if (fd == atc_dev_fd) {
                usleep(10*1000); //let atchannel.c read at response.
                if (modem_reset_flag)
                    goto atc_proxy_loop_exit;
            }
            else {
                ATC_PROXY_CONNECTION *connection = NULL;

                nreads = read(fd, pATC, sizeof(atc_buf));
                if (nreads <= 0) {
                    dprintf("%s read=%d errno: %d (%s)",  __func__, (int)nreads, errno, strerror(errno));
                    cleanup_atc_connection(fd);
                    break;
                }

                pthread_mutex_lock(&atc_proxy_connection_mutex);
                qlist_for_each(con_node, &atc_proxy_connection) {
                    atc_con = qnode_to_item(con_node, ATC_PROXY_CONNECTION, qnode);
                    if (atc_con->ClientFd == fd) {
                        connection = atc_con;
                        break;
                    }
                }
                pthread_mutex_unlock(&atc_proxy_connection_mutex);
                if (connection == NULL || proxy_stream_feed(&connection->input,
                    pATC, (size_t)nreads, dispatch_at_command, connection) != 0)
                    cleanup_atc_connection(fd);
            }
        }
    }

atc_proxy_loop_exit:
    at_close();
    for (;;) {
        int client_fd = -1;
        pthread_mutex_lock(&atc_proxy_connection_mutex);
        if (!qlist_empty(&atc_proxy_connection)) {
            ATC_PROXY_CONNECTION *atc_con = qnode_to_item(qlist_head(&atc_proxy_connection), ATC_PROXY_CONNECTION, qnode);
            client_fd = atc_con->ClientFd;
        }
        pthread_mutex_unlock(&atc_proxy_connection_mutex);
        if (client_fd < 0)
            break;
        cleanup_atc_connection(client_fd);
    }
    atc_dev_fd = -1;
    dprintf("%s exit, thread_id %p\n", __func__, (void *)pthread_self());

    return NULL;
}

static void usage(void) {
    dprintf(" -d <device_name>                      A valid atc device\n"
            "                                       default /dev/ttyUSB2, but /dev/ttyUSB2 may be invalid\n"
            " -i <netcard_name>                     netcard name\n"
            " -v                                    Will show all details\n");
}

static void sig_action(int sig) {
    if (atc_proxy_quit == 0) {
        atc_proxy_quit = 1;
        if (thread_id)
            pthread_kill(thread_id, sig);
    }
}

int main(int argc, char *argv[]) {
    int opt;
    char atc_dev[32+1] = "/dev/ttyUSB2";
    int retry_times = 0;
    char servername[64] = {0};

    optind = 1;
    signal(SIGINT, sig_action);
    signal(SIGPIPE, SIG_IGN);
    qlist_init(&atc_proxy_connection);

    while ( -1 != (opt = getopt(argc, argv, "d:i:vh"))) {
        switch (opt) {
            case 'd':
                if (optarg[0] == '\0' ||
                    snprintf(atc_dev, sizeof(atc_dev), "%s", optarg) >= (int)sizeof(atc_dev)) {
                    dprintf("device name is empty or too long\n");
                    return 1;
                }
                break;
            case 'v':
                verbose_debug = 1;
                break;
            default:
                usage();
                return 0;
        }
    }

    if (access(atc_dev, R_OK | W_OK)) {
        dprintf("Fail to access %s, errno: %d (%s). break\n", atc_dev, errno, strerror(errno));
        return -1;
    }

    snprintf(servername, sizeof(servername), "quectel-atc-proxy%c", atc_dev[strlen(atc_dev) - 1]);
    dprintf("Will use atc-dev='%s', proxy='%s'\n", atc_dev, servername);

    while (atc_proxy_quit == 0) {
        if (access(atc_dev, R_OK | W_OK)) {
            dprintf("Fail to access %s, errno: %d (%s). continue\n", atc_dev, errno, strerror(errno));
            // wait device
            sleep(3);
            continue;
        }

        atc_dev_fd = open(atc_dev, O_RDWR | O_NONBLOCK | O_NOCTTY);
        if (atc_dev_fd == -1) {
            dprintf("Failed to open %s, errno: %d (%s). break\n", atc_dev, errno, strerror(errno));
            return -1;
        }
        cfmakenoblock(atc_dev_fd);
        if (at_open(atc_dev_fd, onUnsolicited, 1)) {
            close(atc_dev_fd);
            atc_dev_fd = -1;
        }
        at_set_on_timeout(onTimeout);
        at_set_on_reader_closed(onClose);

        /* no atc_proxy_loop lives, create one */
        pthread_create(&thread_id, NULL, atc_proxy_loop, NULL);
        /* try to redo init if failed, init function must be successfully */
        while (atc_proxy_init() != 0) {
            if (retry_times < 5) {
                dprintf("fail to init proxy, try again in 2 seconds.\n");
                sleep(2);
                retry_times++;
            } else {
                dprintf("has failed too much times, restart the modem and have a try...\n");
                break;
            }
            /* break loop if modem is detached */
            if (access(atc_dev, F_OK|R_OK|W_OK))
                break;
        }
        retry_times = 0;
        atc_start_server(servername);
        if (atc_proxy_server_fd == -1)
            pthread_cancel(thread_id); 
        pthread_join(thread_id, NULL);

        /* close local server at last */
        atc_close_server(servername);
        close(atc_dev_fd);
        /* DO RESTART IN 20s IF MODEM RESET ITSELF */
        if (modem_reset_flag) {
            unsigned int time_to_wait = 20;
            while (time_to_wait) {
                time_to_wait = sleep(time_to_wait);
            }
            modem_reset_flag = 0;
        }
    }

    return 0;
}
