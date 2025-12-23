


#include <sys/socket.h>
#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdlib.h>
#include <time.h>

#include <pthread.h>
#include <sys/poll.h>
#include <sys/epoll.h>
#include <sys/time.h>
#include <fcntl.h>


#define BUFFER_LENGTH		512

#include "../include/logger.h"

// 回调函数类型定义
typedef int (*RCALLBACK)(int fd);

// listenfd
// EPOLLIN --> 
int accept_cb(int fd);
// clientfd
// 
int recv_cb(int fd);
int send_cb(int fd);

// conn, fd, buffer, callback
struct conn_item {
	int fd;
	
	char rbuffer[BUFFER_LENGTH];
	int rlen;
	char wbuffer[BUFFER_LENGTH];
	int wlen;

	union {
		RCALLBACK accept_callback;
		RCALLBACK recv_callback;
	} recv_t;
	RCALLBACK send_callback;
};
// libevent --> 


int epfd = 0;
struct conn_item connlist[1048576] = {0}; // 1024  2G     2 * 512 * 1024 * 1024 
// list
struct timeval zvoice_king;
// 
// 1000000

#define TIME_SUB_MS(tv1, tv2)  ((tv1.tv_sec - tv2.tv_sec) * 1000 + (tv1.tv_usec - tv2.tv_usec) / 1000)


int set_event(int fd, int event, int flag) {
    struct epoll_event ev;
    ev.events = event;
    ev.data.fd = fd;
    
    int ret;
    if (flag) { // add event
        ret = epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
        if (ret < 0) {
            log_message(LOG_LEVEL_ERROR, "epoll_ctl ADD failed for fd %d: %s", fd, strerror(errno));
            return -1;
        }
        log_message(LOG_LEVEL_DEBUG, "Added event 0x%x for fd %d", event, fd);
    } else { // modify event
        ret = epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev);
        if (ret < 0) {
            log_message(LOG_LEVEL_ERROR, "epoll_ctl MOD failed for fd %d: %s", fd, strerror(errno));
            return -1;
        }
        log_message(LOG_LEVEL_DEBUG, "Modified event 0x%x for fd %d", event, fd);
    }
    
    return 0;
}

int accept_cb(int fd) {
    struct sockaddr_in clientaddr;
    socklen_t len = sizeof(clientaddr);
    
    int clientfd = accept(fd, (struct sockaddr*)&clientaddr, &len);
    if (clientfd < 0) {
        if (errno == EINTR || errno == EAGAIN) {
            log_message(LOG_LEVEL_DEBUG, "accept interrupted or would block");
            return 0;
        }
        log_message(LOG_LEVEL_ERROR, "accept failed: %s", strerror(errno));
        return -1;
    }
    
    log_message(LOG_LEVEL_INFO, "New connection from %s:%d, clientfd %d", 
               inet_ntoa(clientaddr.sin_addr), ntohs(clientaddr.sin_port), clientfd);
    
    // 设置非阻塞模式
    int flags = fcntl(clientfd, F_GETFL, 0);
    if (flags < 0) {
        log_message(LOG_LEVEL_ERROR, "fcntl F_GETFL failed for fd %d: %s", 
                   clientfd, strerror(errno));
        close(clientfd);
        return -1;
    }
    if (fcntl(clientfd, F_SETFL, flags | O_NONBLOCK) < 0) {
        log_message(LOG_LEVEL_ERROR, "fcntl F_SETFL O_NONBLOCK failed for fd %d: %s", 
                   clientfd, strerror(errno));
        close(clientfd);
        return -1;
    }
    
    if (set_event(clientfd, EPOLLIN, 1) < 0) {
        close(clientfd);
        return -1;
    }

    // 初始化连接结构
    connlist[clientfd].fd = clientfd;
    memset(connlist[clientfd].rbuffer, 0, BUFFER_LENGTH);
    connlist[clientfd].rlen = 0;
    memset(connlist[clientfd].wbuffer, 0, BUFFER_LENGTH);
    connlist[clientfd].wlen = 0;
    
    connlist[clientfd].recv_t.recv_callback = recv_cb;
    connlist[clientfd].send_callback = send_cb;

    // 定期输出连接信息
    if ((clientfd % 1000) == 999) {
        struct timeval tv_cur;
        gettimeofday(&tv_cur, NULL);
        int time_used = TIME_SUB_MS(tv_cur, zvoice_king);

        memcpy(&zvoice_king, &tv_cur, sizeof(struct timeval));
        
        log_message(LOG_LEVEL_INFO, "clientfd : %d, time_used: %d ms", clientfd, time_used);
    }

    return clientfd;
}

int recv_cb(int fd) { // fd --> EPOLLIN
    char *buffer = connlist[fd].rbuffer;
    int idx = connlist[fd].rlen;
    
    int count = recv(fd, buffer+idx, BUFFER_LENGTH-idx, 0);
    if (count < 0) {
        if (errno == EINTR || errno == EAGAIN) {
            log_message(LOG_LEVEL_DEBUG, "recv interrupted or would block for fd %d", fd);
            return 0;
        }
        log_message(LOG_LEVEL_ERROR, "recv failed for fd %d: %s", fd, strerror(errno));
        goto cleanup;
    } else if (count == 0) {
        log_message(LOG_LEVEL_INFO, "Client fd %d disconnected", fd);
        goto cleanup;
    }
    
    connlist[fd].rlen += count;
    log_message(LOG_LEVEL_DEBUG, "Received %d bytes from fd %d, total buffer length: %d", count, fd, connlist[fd].rlen);

#if 1 //echo: need to send
    memcpy(connlist[fd].wbuffer, connlist[fd].rbuffer, connlist[fd].rlen);
    connlist[fd].wlen = connlist[fd].rlen;
    connlist[fd].rlen = 0;
    log_message(LOG_LEVEL_DEBUG, "Prepared echo response for fd %d, length: %d", fd, connlist[fd].wlen);
#else
    //http_request(&connlist[fd]);
    //http_response(&connlist[fd]);
#endif

    if (set_event(fd, EPOLLOUT, 0) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to set EPOLLOUT event for fd %d", fd);
        goto cleanup;
    }
    
    return count;
    
cleanup:
    if (epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to delete fd %d from epoll: %s", fd, strerror(errno));
    }
    close(fd);
    return -1;
}

int send_cb(int fd) {
    char *buffer = connlist[fd].wbuffer;
    int len = connlist[fd].wlen;

    int count = send(fd, buffer, len, 0);
    if (count < 0) {
        if (errno == EINTR || errno == EAGAIN) {
            log_message(LOG_LEVEL_DEBUG, "send interrupted or would block for fd %d", fd);
            return 0;
        }
        log_message(LOG_LEVEL_ERROR, "send failed for fd %d: %s", fd, strerror(errno));
        goto cleanup;
    } else if (count == 0) {
        log_message(LOG_LEVEL_INFO, "send returned 0 bytes for fd %d, closing connection", fd);
        goto cleanup;
    }

    log_message(LOG_LEVEL_DEBUG, "Sent %d bytes to fd %d, total %d bytes", count, fd, len);

    // 重置发送缓冲区
    connlist[fd].wlen = 0;
    memset(connlist[fd].wbuffer, 0, BUFFER_LENGTH);
    
    // 设置为读事件，准备接收新数据
    if (set_event(fd, EPOLLIN, 0) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to set EPOLLIN event for fd %d", fd);
        goto cleanup;
    }

    return count;
    
cleanup:
    if (epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to delete fd %d from epoll: %s", fd, strerror(errno));
    }
    close(fd);
    return -1;
}


int init_server(unsigned short port) {
    // 创建socket
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        log_message(LOG_LEVEL_ERROR, "socket creation failed: %s", strerror(errno));
        return -1;
    }
    log_message(LOG_LEVEL_DEBUG, "Created socket with fd %d", sockfd);
    
    // 设置SO_REUSEADDR选项
    int reuse = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        log_message(LOG_LEVEL_ERROR, "setsockopt SO_REUSEADDR failed: %s", strerror(errno));
        close(sockfd);
        return -1;
    }
    
    // 绑定地址
    struct sockaddr_in serveraddr;
    memset(&serveraddr, 0, sizeof(struct sockaddr_in));
    serveraddr.sin_family = AF_INET;
    serveraddr.sin_addr.s_addr = htonl(INADDR_ANY);
    serveraddr.sin_port = htons(port);
    
    if (bind(sockfd, (struct sockaddr*)&serveraddr, sizeof(struct sockaddr)) < 0) {
        log_message(LOG_LEVEL_ERROR, "bind failed: %s", strerror(errno));
        close(sockfd);
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "Bound socket to port %d", port);
    
    // 开始监听
    if (listen(sockfd, 10) < 0) {
        log_message(LOG_LEVEL_ERROR, "listen failed: %s", strerror(errno));
        close(sockfd);
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "Listening on port %d", port);
    
    return sockfd;
}

// tcp 
int main() {
    int port_count = 20;
    unsigned short port = 2048;
    int i = 0;
    
    // 创建epoll实例
    epfd = epoll_create(1); // int size
    if (epfd < 0) {
        log_message(LOG_LEVEL_ERROR, "epoll_create failed: %s", strerror(errno));
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "Created epoll instance with fd %d", epfd);

    // 初始化服务器端口
    for (i = 0; i < port_count; i++) {
        int sockfd = init_server(port + i);  // 2048, 2049, 2050, 2051 ... 2057
        if (sockfd < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to initialize server on port %d", port + i);
            continue;
        }
        connlist[sockfd].fd = sockfd;
        connlist[sockfd].recv_t.accept_callback = accept_cb;
        if (set_event(sockfd, EPOLLIN, 1) < 0) {
            log_message(LOG_LEVEL_ERROR, "Failed to set event for listen sockfd %d", sockfd);
            close(sockfd);
            continue;
        }
    }

    gettimeofday(&zvoice_king, NULL);

    struct epoll_event events[1024] = {0};
    log_message(LOG_LEVEL_INFO, "Reactor started, listening on %d ports", port_count);
    
    while (1) { // mainloop();
        int nready = epoll_wait(epfd, events, 1024, -1); // 
        if (nready < 0) {
            if (errno == EINTR) {
                log_message(LOG_LEVEL_DEBUG, "epoll_wait interrupted by signal");
                continue;
            }
            log_message(LOG_LEVEL_ERROR, "epoll_wait failed: %s", strerror(errno));
            break;
        }
        
        log_message(LOG_LEVEL_DEBUG, "epoll_wait returned %d events", nready);

        int i = 0;
        for (i = 0; i < nready; i++) {
            int connfd = events[i].data.fd;
            
            // 处理错误事件
            if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                log_message(LOG_LEVEL_ERROR, "Epoll error event 0x%x for fd %d", events[i].events, connfd);
                epoll_ctl(epfd, EPOLL_CTL_DEL, connfd, NULL);
                close(connfd);
                continue;
            }
            
            if (events[i].events & EPOLLIN) { // 可读事件
                log_message(LOG_LEVEL_DEBUG, "EPOLLIN event for fd %d", connfd);
                int count = connlist[connfd].recv_t.recv_callback(connfd);
                if (count < 0) {
                    log_message(LOG_LEVEL_DEBUG, "Read callback returned error for fd %d", connfd);
                }
            } else if (events[i].events & EPOLLOUT) { // 可写事件
                log_message(LOG_LEVEL_DEBUG, "EPOLLOUT event for fd %d", connfd);
                int count = connlist[connfd].send_callback(connfd);
                if (count < 0) {
                    log_message(LOG_LEVEL_DEBUG, "Write callback returned error for fd %d", connfd);
                }
            }
        }
    }

    // 清理资源
    close(epfd);
    log_message(LOG_LEVEL_INFO, "Reactor stopped");
    
    return 0;
}




