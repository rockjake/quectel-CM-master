/*
    Copyright 2025 Quectel Wireless Solutions Co.,Ltd

    Quectel hereby grants customers of Quectel a license to use, modify,
    distribute and publish the Software in binary form provided that
    customers shall have no right to reverse engineer, reverse assemble,
    decompile or reduce to source code form any portion of the Software. 
    Under no circumstances may customers modify, demonstrate, use, deliver 
    or disclose any portion of the Software in source code form.
*/

#include <sys/time.h>
#include <net/if.h>
#include <dirent.h>
#include <limits.h>
typedef unsigned short sa_family_t;
#include <linux/un.h>

#if defined(__STDC__)
#include <stdarg.h>
#define __V(x)	x
#else
#include <varargs.h>
#define __V(x)	(va_alist) va_dcl
#define const
#define volatile
#endif

#include <syslog.h>

#include "QMIThread.h"

pthread_mutex_t cm_command_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cm_command_cond = PTHREAD_COND_INITIALIZER;
unsigned int cm_recv_buf[1024];

int cm_open_dev(const char *dev) {
    int fd;

    fd = open(dev, O_RDWR | O_NONBLOCK | O_NOCTTY);
    if (fd != -1) {
        fcntl(fd, F_SETFL, fcntl(fd,F_GETFL) | O_NONBLOCK);
        fcntl(fd, F_SETFD, FD_CLOEXEC);

        if (!strncmp(dev, "/dev/tty", strlen("/dev/tty")))
        {
            //disable echo on serial ports 
            struct termios  ios;

            memset(&ios, 0, sizeof(ios));
            tcgetattr( fd, &ios );
            cfmakeraw(&ios);
            cfsetispeed(&ios, B115200);
            cfsetospeed(&ios, B115200);
            tcsetattr( fd, TCSANOW, &ios );
            tcflush(fd, TCIOFLUSH);
        }
    } else {
        dbg_time("Failed to open %s, errno: %d (%s)", dev, errno, strerror(errno));
    }

    return fd;
}

int cm_open_proxy(const char *name) {
    int sockfd = -1;
    int reuse_addr = 1;
    struct sockaddr_un sockaddr;
    socklen_t alen;

    /*Create server socket*/
    sockfd = socket(AF_LOCAL, SOCK_STREAM, 0);
    if (sockfd < 0)
        return sockfd;

    memset(&sockaddr, 0, sizeof(sockaddr));
    sockaddr.sun_family = AF_LOCAL;
    sockaddr.sun_path[0] = 0;
    memcpy(sockaddr.sun_path + 1, name, strlen(name) );

    alen = strlen(name) + offsetof(struct sockaddr_un, sun_path) + 1;
    if(connect(sockfd, (struct sockaddr *)&sockaddr, alen) < 0) {
        close(sockfd);
        dbg_time("connect %s errno: %d (%s)", name, errno, strerror(errno));
        return -1;
    }
    setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse_addr,sizeof(reuse_addr));
    fcntl(sockfd, F_SETFL, fcntl(sockfd,F_GETFL) | O_NONBLOCK);
    fcntl(sockfd, F_SETFD, FD_CLOEXEC);

    dbg_time("connect to %s sockfd = %d", name, sockfd);

    return sockfd;
}

static void setTimespecRelative(struct timespec *p_ts, long long msec)
{
    struct timeval tv;

    gettimeofday(&tv, (struct timezone *) NULL);

    /* what's really funny about this is that I know
       pthread_cond_timedwait just turns around and makes this
       a relative time again */
    p_ts->tv_sec = tv.tv_sec + (msec / 1000);
    p_ts->tv_nsec = (tv.tv_usec + (msec % 1000) * 1000L ) * 1000L;
    if ((unsigned long)p_ts->tv_nsec >= 1000000000UL) {
        p_ts->tv_sec += 1;
        p_ts->tv_nsec -= 1000000000UL;
    }
}

int pthread_cond_timeout_np(pthread_cond_t *cond, pthread_mutex_t * mutex, unsigned msecs) {
    if (msecs != 0) {
        unsigned i;
        unsigned t = msecs/4;
        int ret = 0;

        if (t == 0)
            t = 1;

        for (i = 0; i < msecs; i += t) {
            struct timespec ts;
            setTimespecRelative(&ts, t);
//very old uclibc do not support pthread_condattr_setclock(CLOCK_MONOTONIC)
            ret = pthread_cond_timedwait(cond, mutex, &ts); //to advoid system time change
            if (ret != ETIMEDOUT) {
                if(ret) dbg_time("ret=%d, msecs=%u, t=%u", ret, msecs, t);
                break;
            }
        }

        return ret;
    } else {
        return pthread_cond_wait(cond, mutex);
    }
}

const char * get_time(void) {
    static __thread char time_buf[32];
    struct timeval  tv;
    time_t time;
    suseconds_t millitm;
    struct tm ti;

    gettimeofday (&tv, NULL);

    time= tv.tv_sec;
    millitm = (tv.tv_usec + 500) / 1000;

    if (millitm == 1000) {
        ++time;
        millitm = 0;
    }

    if (localtime_r(&time, &ti) == NULL) {
        time_buf[0] = '\0';
        return time_buf;
    }

    snprintf(time_buf, sizeof(time_buf), "%02d-%02d_%02d:%02d:%02d:%03d",
        ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec,
        (int)millitm);
    return time_buf;
}

unsigned long clock_msec(void)
{
	struct timespec tm;
	clock_gettime( CLOCK_MONOTONIC, &tm);
	return (unsigned long)(tm.tv_sec*1000 + (tm.tv_nsec/1000000));
}

FILE *logfilefp = NULL;

static void free_dns_info(char **dns_info, size_t dns_count)
{
    size_t i;

    for (i = 0; i < dns_count; i++)
        free(dns_info[i]);
    free(dns_info);
}

void update_resolv_conf(int iptype, const char *ifname, const char *dns1, const char *dns2) {
    const char *dns_file = "/etc/resolv.conf";
    FILE *dns_fp;
    char dns_line[256];
    char **dns_info = NULL;
    char dns_tag[64];
    int dns_match = 0;
    size_t dns_count = 0;
    size_t dns_capacity = 0;

    snprintf(dns_tag, sizeof(dns_tag), "# IPV%d %s", iptype, ifname);

    dns_fp = fopen(dns_file, "r");
    if (dns_fp) {
        while (fgets(dns_line, sizeof(dns_line), dns_fp) != NULL) {
            size_t line_len = strlen(dns_line);

            if (line_len > 0 && dns_line[line_len - 1] == '\n')
                dns_line[--line_len] = '\0';
            //dbg_time("%s", dns_line);
            if (strstr(dns_line, dns_tag)) {
                dns_match++;
                continue;
            }

            if (dns_count == dns_capacity) {
                size_t new_capacity = dns_capacity ? dns_capacity * 2 : 16;
                char **new_info = realloc(dns_info, new_capacity * sizeof(*new_info));

                if (new_info == NULL) {
                    dbg_time("realloc resolv.conf lines failed");
                    fclose(dns_fp);
                    free_dns_info(dns_info, dns_count);
                    return;
                }
                dns_info = new_info;
                dns_capacity = new_capacity;
            }

            dns_info[dns_count] = strdup(dns_line);
            if (dns_info[dns_count] == NULL) {
                dbg_time("strdup resolv.conf line failed");
                fclose(dns_fp);
                free_dns_info(dns_info, dns_count);
                return;
            }
            dns_count++;
        }

        fclose(dns_fp);
    }
    else if (errno != ENOENT) {
        dbg_time("fopen %s fail, errno:%d (%s)", dns_file, errno, strerror(errno));
        return;
    }
    
    if (dns1 == NULL && dns_match == 0) {
        free_dns_info(dns_info, dns_count);
        return;
    }

    dns_fp = fopen(dns_file, "w");
    if (dns_fp) {
        if (dns1)
            fprintf(dns_fp, "nameserver %s %s\n", dns1, dns_tag);
        if (dns2)
            fprintf(dns_fp, "nameserver %s %s\n", dns2, dns_tag);
        
        for (size_t i = 0; i < dns_count; i++)
            fprintf(dns_fp, "%s\n", dns_info[i]);
        fclose(dns_fp);
    }
    else {
        dbg_time("fopen %s fail, errno:%d (%s)", dns_file, errno, strerror(errno));
    }

    free_dns_info(dns_info, dns_count);
}

static int cmdline_matches(const char *cmdline, size_t cmdline_len,
    const char *program_name, const char *pdp_arg)
{
    const char *cmdline_end = cmdline + cmdline_len;
    const char *arg_end;
    const char *program;
    size_t program_len = strlen(program_name);
    size_t pdp_arg_len = strlen(pdp_arg);

    arg_end = memchr(cmdline, '\0', cmdline_len);
    if (arg_end == NULL)
        return 0;

    program = strrchr(cmdline, '/');
    program = program ? program + 1 : cmdline;
    if ((size_t)(arg_end - program) != program_len ||
        memcmp(program, program_name, program_len) != 0)
        return 0;

    cmdline = arg_end + 1;
    while (cmdline < cmdline_end) {
        arg_end = memchr(cmdline, '\0', (size_t)(cmdline_end - cmdline));
        if (arg_end == NULL)
            arg_end = cmdline_end;

        if ((size_t)(arg_end - cmdline) == 2 &&
            memcmp(cmdline, "-n", 2) == 0) {
            const char *value = arg_end + 1;
            const char *value_end;

            if (value >= cmdline_end)
                return 0;
            value_end = memchr(value, '\0', (size_t)(cmdline_end - value));
            if (value_end == NULL)
                value_end = cmdline_end;

            return (size_t)(value_end - value) == pdp_arg_len &&
                memcmp(value, pdp_arg, pdp_arg_len) == 0;
        }

        cmdline = arg_end < cmdline_end ? arg_end + 1 : cmdline_end;
    }

    return 0;
}

pid_t getpid_by_pdp(int pdp, const char *program_name)
{
    DIR *proc_dir;
    struct dirent *entry;
    char pdp_arg[16];

    if (program_name == NULL || *program_name == '\0')
        return -1;

    snprintf(pdp_arg, sizeof(pdp_arg), "%d", pdp);
    proc_dir = opendir("/proc");
    if (proc_dir == NULL) {
        dbg_time("opendir /proc failed, errno = %d (%s)", errno, strerror(errno));
        return -1;
    }

    while ((entry = readdir(proc_dir)) != NULL) {
        char *pid_end;
        long parsed_pid;
        char cmdline_path[PATH_MAX];
        char cmdline[4096];
        ssize_t nread;
        int fd;

        errno = 0;
        parsed_pid = strtol(entry->d_name, &pid_end, 10);
        if (errno != 0 || *entry->d_name == '\0' || *pid_end != '\0' ||
            parsed_pid <= 0 || parsed_pid > INT_MAX)
            continue;

        snprintf(cmdline_path, sizeof(cmdline_path), "/proc/%s/cmdline",
            entry->d_name);
        fd = open(cmdline_path, O_RDONLY | O_CLOEXEC);
        if (fd == -1)
            continue;

        do {
            nread = read(fd, cmdline, sizeof(cmdline));
        } while (nread < 0 && errno == EINTR);
        close(fd);

        if (nread > 0 && cmdline_matches(cmdline, (size_t)nread,
                program_name, pdp_arg)) {
            closedir(proc_dir);
            return (pid_t)parsed_pid;
        }
    }

    closedir(proc_dir);
    return -1;
}

void ql_get_driver_rmnet_info(PROFILE_T *profile, RMNET_INFO *rmnet_info) {
    int ifc_ctl_sock;
    struct ifreq ifr;
    int rc;
    int request = 0x89F3;
    unsigned char data[512];

    memset(rmnet_info, 0x00, sizeof(*rmnet_info));

    ifc_ctl_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (ifc_ctl_sock <= 0) {
        dbg_time("socket() failed: %s\n", strerror(errno));
        return;
    }
    
    memset(&ifr, 0, sizeof(struct ifreq));
    strncpy(ifr.ifr_name, profile->usbnet_adapter, IFNAMSIZ);
    ifr.ifr_name[IFNAMSIZ - 1] = 0;    
    ifr.ifr_ifru.ifru_data = (void *)data;
        
    rc = ioctl(ifc_ctl_sock, request, &ifr);
    if (rc < 0) {
        if (errno != ENOTSUP)
            dbg_time("ioctl(0x%x, qmap_settings) errno:%d (%s), rc=%d", request, errno, strerror(errno), rc);
    }
    else {
        memcpy(rmnet_info, data, sizeof(*rmnet_info));
    }

    close(ifc_ctl_sock);
}

void ql_set_driver_qmap_setting(PROFILE_T *profile, QMAP_SETTING *qmap_settings) {
    int ifc_ctl_sock;
    struct ifreq ifr;
    int rc;
    int request = 0x89F2;

    ifc_ctl_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (ifc_ctl_sock <= 0) {
        dbg_time("socket() failed: %s\n", strerror(errno));
        return;
    }
    
    memset(&ifr, 0, sizeof(struct ifreq));
    strncpy(ifr.ifr_name, profile->usbnet_adapter, IFNAMSIZ);
    ifr.ifr_name[IFNAMSIZ - 1] = 0;    
    ifr.ifr_ifru.ifru_data = (void *)qmap_settings;
        
    rc = ioctl(ifc_ctl_sock, request, &ifr);
    if (rc < 0) {
        dbg_time("ioctl(0x%x, qmap_settings) failed: %s, rc=%d", request, strerror(errno), rc);
    }

    close(ifc_ctl_sock);	
}

void copy_string(char *dest, const char *src, size_t dest_size)
{
    size_t i;

    if (dest_size == 0)
        return;

    for (i = 0; i + 1 < dest_size && src[i] != '\0'; i++)
        dest[i] = src[i];

    dest[i] = '\0';
}
