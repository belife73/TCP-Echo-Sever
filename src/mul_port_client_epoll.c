

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/time.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <errno.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <fcntl.h>


#define MAX_BUFFER		128
#define MAX_EPOLLSIZE	(384*1024)
#define DEFAULT_MAX_PORT	20
#define DEFAULT_MAX_CONNECTIONS	340000
#define DEFAULT_SLEEP_US	500

#define TIME_SUB_MS(tv1, tv2)  ((tv1.tv_sec - tv2.tv_sec) * 1000 + (tv1.tv_usec - tv2.tv_usec) / 1000)

// 配置选项结构
typedef struct {
    const char *ip;
    int base_port;
    int max_connections;
    int max_port;
    int sleep_us;
} client_config_t;

#include "../include/logger.h"

int isContinue = 0;

static int ntySetNonblock(int fd) {
	int flags;

	flags = fcntl(fd, F_GETFL, 0);
	if (flags < 0) {
        log_message(LOG_LEVEL_ERROR, "fcntl F_GETFL failed for fd %d: %s", fd, strerror(errno));
        return flags;
    }
	flags |= O_NONBLOCK;
	if (fcntl(fd, F_SETFL, flags) < 0) {
        log_message(LOG_LEVEL_ERROR, "fcntl F_SETFL O_NONBLOCK failed for fd %d: %s", fd, strerror(errno));
        return -1;
    }
    log_message(LOG_LEVEL_DEBUG, "Set fd %d to non-blocking mode", fd);
	return 0;
}

static int ntySetReUseAddr(int fd) {
	int reuse = 1;
    int ret = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (char *)&reuse, sizeof(reuse));
    if (ret < 0) {
        log_message(LOG_LEVEL_ERROR, "setsockopt SO_REUSEADDR failed for fd %d: %s", fd, strerror(errno));
    } else {
        log_message(LOG_LEVEL_DEBUG, "Set SO_REUSEADDR for fd %d", fd);
    }
    return ret;
}



// 打印使用帮助
void print_usage(const char *progname) {
    log_message(LOG_LEVEL_INFO, "Usage: %s ip port [options]", progname);
    log_message(LOG_LEVEL_INFO, "Options:");
    log_message(LOG_LEVEL_INFO, "  -c <max_connections>  Maximum number of connections (default: %d)", DEFAULT_MAX_CONNECTIONS);
    log_message(LOG_LEVEL_INFO, "  -p <max_port>         Maximum port range to use (default: %d)", DEFAULT_MAX_PORT);
    log_message(LOG_LEVEL_INFO, "  -s <sleep_us>         Sleep time between connection attempts (default: %d us)", DEFAULT_SLEEP_US);
    log_message(LOG_LEVEL_INFO, "  -h                    Print this help message");
}

// 解析命令行参数
void parse_args(int argc, char **argv, client_config_t *config) {
    // 设置默认值
    config->max_connections = DEFAULT_MAX_CONNECTIONS;
    config->max_port = DEFAULT_MAX_PORT;
    config->sleep_us = DEFAULT_SLEEP_US;
    
    // 解析必选参数
    if (argc <= 2) {
        print_usage(argv[0]);
        exit(0);
    }
    
    config->ip = argv[1];
    config->base_port = atoi(argv[2]);
    
    // 解析可选参数
    int opt;
    while ((opt = getopt(argc, argv, "c:p:s:h")) != -1) {
        switch (opt) {
            case 'c':
                config->max_connections = atoi(optarg);
                break;
            case 'p':
                config->max_port = atoi(optarg);
                break;
            case 's':
                config->sleep_us = atoi(optarg);
                break;
            case 'h':
                print_usage(argv[0]);
                exit(0);
            default:
                print_usage(argv[0]);
                exit(1);
        }
    }
    
    // 验证参数
    if (config->max_connections <= 0 || config->max_connections > MAX_EPOLLSIZE) {
        log_message(LOG_LEVEL_WARN, "Invalid max_connections %d, using default %d", 
                   config->max_connections, DEFAULT_MAX_CONNECTIONS);
        config->max_connections = DEFAULT_MAX_CONNECTIONS;
    }
    
    if (config->max_port <= 0) {
        log_message(LOG_LEVEL_WARN, "Invalid max_port %d, using default %d", 
                   config->max_port, DEFAULT_MAX_PORT);
        config->max_port = DEFAULT_MAX_PORT;
    }
    
    if (config->sleep_us < 0) {
        log_message(LOG_LEVEL_WARN, "Invalid sleep_us %d, using default %d", 
                   config->sleep_us, DEFAULT_SLEEP_US);
        config->sleep_us = DEFAULT_SLEEP_US;
    }
}

int main(int argc, char **argv) {
    client_config_t config;
    parse_args(argc, argv, &config);

    int connections = 0;
    char buffer[128] = {0};
    int i = 0, index = 0;

    struct epoll_event events[MAX_EPOLLSIZE];
    
    int epoll_fd = epoll_create(MAX_EPOLLSIZE);
    if (epoll_fd < 0) {
        log_message(LOG_LEVEL_ERROR, "epoll_create failed: %s", strerror(errno));
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "Created epoll instance with fd %d", epoll_fd);
    
    strcpy(buffer, " Data From MulClient\n");
        
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(struct sockaddr_in));
    
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr(config.ip);
    if (addr.sin_addr.s_addr == INADDR_NONE) {
        log_message(LOG_LEVEL_ERROR, "Invalid IP address: %s", config.ip);
        close(epoll_fd);
        return -1;
    }

    struct timeval tv_begin;
    gettimeofday(&tv_begin, NULL);

    log_message(LOG_LEVEL_INFO, "Starting multiple port client, connecting to %s:%d", 
               config.ip, config.base_port);
    log_message(LOG_LEVEL_INFO, "Configuration: max_connections=%d, max_port=%d, sleep_us=%d", 
               config.max_connections, config.max_port, config.sleep_us);

    while (1) {
        if (++index >= config.max_port) index = 0;
        
        struct epoll_event ev;
        int sockfd = 0;

        if (connections < config.max_connections && !isContinue) {
            sockfd = socket(AF_INET, SOCK_STREAM, 0);
            if (sockfd == -1) {
                log_message(LOG_LEVEL_ERROR, "socket creation failed: %s", strerror(errno));
                continue;
            }

            //ntySetReUseAddr(sockfd);
            addr.sin_port = htons(config.base_port + index);

            if (connect(sockfd, (struct sockaddr*)&addr, sizeof(struct sockaddr_in)) < 0) {
                if (errno != EINTR) {
                    log_message(LOG_LEVEL_ERROR, "connect to %s:%d failed: %s", 
                               config.ip, config.base_port + index, strerror(errno));
                }
                close(sockfd);
                continue;
            }
            
            // 设置非阻塞模式和地址重用
            if (ntySetNonblock(sockfd) < 0 || ntySetReUseAddr(sockfd) < 0) {
                close(sockfd);
                continue;
            }

            sprintf(buffer, "Hello Server: client --> %d\n", connections);
            ssize_t send_len = send(sockfd, buffer, strlen(buffer), 0);
            if (send_len < 0) {
                if (errno != EINTR && errno != EAGAIN) {
                    log_message(LOG_LEVEL_ERROR, "send failed for sockfd %d: %s", sockfd, strerror(errno));
                    close(sockfd);
                    continue;
                }
            } else {
                log_message(LOG_LEVEL_DEBUG, "Sent %ld bytes to sockfd %d: %s", send_len, sockfd, buffer);
            }

            ev.data.fd = sockfd;
            ev.events = EPOLLIN | EPOLLOUT | EPOLLERR | EPOLLHUP;
            int ret = epoll_ctl(epoll_fd, EPOLL_CTL_ADD, sockfd, &ev);
            if (ret < 0) {
                log_message(LOG_LEVEL_ERROR, "epoll_ctl ADD failed for sockfd %d: %s", sockfd, strerror(errno));
                close(sockfd);
                continue;
            }
        
            connections ++;
        }
        
        if (connections % 1000 == 999 || connections >= config.max_connections) {
            struct timeval tv_cur;
            memcpy(&tv_cur, &tv_begin, sizeof(struct timeval));
            
            gettimeofday(&tv_begin, NULL);

            int time_used = TIME_SUB_MS(tv_begin, tv_cur);
            log_message(LOG_LEVEL_INFO, "connections: %d, time_used: %d ms", connections, time_used);

            int nfds = epoll_wait(epoll_fd, events, connections, 100);
            if (nfds < 0) {
                if (errno == EINTR) {
                    log_message(LOG_LEVEL_DEBUG, "epoll_wait interrupted by signal");
                    continue;
                }
                log_message(LOG_LEVEL_ERROR, "epoll_wait failed: %s", strerror(errno));
                break;
            }
            
            log_message(LOG_LEVEL_DEBUG, "epoll_wait returned %d events", nfds);
            
            for (i = 0; i < nfds; i++) {
                int clientfd = events[i].data.fd;

                // 处理错误事件
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    log_message(LOG_LEVEL_ERROR, "Epoll error event 0x%x for clientfd %d", events[i].events, clientfd);
                    // 从epoll中删除并关闭连接
                    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, clientfd, NULL);
                    close(clientfd);
                    connections--;
                    continue;
                }
                
                if (events[i].events & EPOLLOUT) {
                    sprintf(buffer, "data from client %d\n", clientfd);
                    ssize_t send_len = send(clientfd, buffer, strlen(buffer), 0);
                    if (send_len < 0) {
                        if (errno != EINTR && errno != EAGAIN) {
                            log_message(LOG_LEVEL_ERROR, "send failed for clientfd %d: %s", clientfd, strerror(errno));
                            // 从epoll中删除并关闭连接
                            epoll_ctl(epoll_fd, EPOLL_CTL_DEL, clientfd, NULL);
                            close(clientfd);
                            connections--;
                        }
                    } else {
                        log_message(LOG_LEVEL_DEBUG, "Sent %ld bytes to clientfd %d: %s", send_len, clientfd, buffer);
                    }
                } else if (events[i].events & EPOLLIN) {
                    char rBuffer[MAX_BUFFER] = {0};
                    ssize_t length = recv(clientfd, rBuffer, MAX_BUFFER, 0);
                    if (length > 0) {
                        log_message(LOG_LEVEL_INFO, "Received %ld bytes from clientfd %d: %s", length, clientfd, rBuffer);

                        if (!strcmp(rBuffer, "quit")) {
                            log_message(LOG_LEVEL_INFO, "Received quit command, stopping connection creation");
                            isContinue = 1;
                        }
                        
                    } else if (length == 0) {
                        log_message(LOG_LEVEL_INFO, "Clientfd %d disconnected", clientfd);
                        // 从epoll中删除并关闭连接
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, clientfd, NULL);
                        close(clientfd);
                        connections--;
                    } else {
                        if (errno == EINTR || errno == EAGAIN) {
                            continue;
                        }
                        log_message(LOG_LEVEL_ERROR, "Error receiving from clientfd %d: %s", clientfd, strerror(errno));
                        // 从epoll中删除并关闭连接
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, clientfd, NULL);
                        close(clientfd);
                        connections--;
                    }
                }
            }
        }

        usleep(config.sleep_us);
    }

    // 清理资源
    close(epoll_fd);
    log_message(LOG_LEVEL_INFO, "Multiple port client stopped");
    return 0;
}



