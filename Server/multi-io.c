#include <sys/socket.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/poll.h>
#include <sys/epoll.h>
#include <stdlib.h>
#include <fcntl.h>

#define MAX_BUF 128
#define MAX_EVENTS 1024
#define SERVER_PORT 2048

// 客户端线程函数
void *client_thread(void *arg)
{
    int clientfd = *((int *)arg);
    free(arg); // 释放动态分配的内存

    printf("Thread started for client %d\n", clientfd);

    while (1) {
        char buffer[MAX_BUF] = {0};
        
        // 接收客户端数据
        ssize_t count = recv(clientfd, buffer, MAX_BUF, 0);
        if (count == 0) {
            printf("Client %d disconnected\n", clientfd);
            break;
        } else if (count < 0) {
            if (errno == EINTR) {
                continue; // 被信号中断，继续接收
            }
            perror("recv error");
            break;
        }
        
        // 确保字符串以null结尾
        buffer[count] = '\0';
        printf("Received from client %d: %s (count: %zd)\n", clientfd, buffer, count);
        
        // 发送数据回客户端
        ssize_t sent = send(clientfd, buffer, count, 0);
        if (sent < 0) {
            perror("send error");
            break;
        }
        printf("Sent to client %d: %s (count: %zd)\n", clientfd, buffer, sent);
    }

    close(clientfd);
    printf("Connection closed for client %d\n", clientfd);
    return NULL;
}

// 初始化服务器套接字
int init_server(void)
{
    // 创建套接字
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("socket creation error");
        return -1;
    }
    
    // 设置端口复用
    int opt = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt error");
        close(sockfd);
        return -1;
    }
    
    // 绑定套接字到指定地址和端口
    struct sockaddr_in serveraddr;
    memset(&serveraddr, 0, sizeof(serveraddr));
    serveraddr.sin_family = AF_INET;
    serveraddr.sin_addr.s_addr = htonl(INADDR_ANY);
    serveraddr.sin_port = htons(SERVER_PORT);
    
    if (bind(sockfd, (struct sockaddr *)&serveraddr, sizeof(serveraddr)) < 0) {
        perror("bind error");
        close(sockfd);
        return -1;
    }
    
    // 监听套接字
    if (listen(sockfd, 10) < 0) {
        perror("listen error");
        close(sockfd);
        return -1;
    }
    
    printf("Server listening on port %d...\n", SERVER_PORT);
    return sockfd;
}

// 单线程单连接模式
void run_single_thread(int sockfd)
{
    printf("Running in single-threaded mode\n");
    
    struct sockaddr_in clientaddr;
    socklen_t clientlen = sizeof(clientaddr);
    
    // 接受单个客户端连接
    int clientfd = accept(sockfd, (struct sockaddr *)&clientaddr, &clientlen);
    if (clientfd < 0) {
        perror("accept error");
        return;
    }
    
    printf("New client connected: %d\n", clientfd);
    
    // 处理客户端数据
    while (1) {
        char buffer[MAX_BUF] = {0};
        ssize_t count = recv(clientfd, buffer, MAX_BUF, 0);
        
        if (count == 0) {
            printf("Client %d disconnected\n", clientfd);
            break;
        } else if (count < 0) {
            perror("recv error");
            break;
        }
        
        buffer[count] = '\0';
        printf("Received: %s (count: %zd)\n", buffer, count);
        
        // 发送数据回客户端
        ssize_t sent = send(clientfd, buffer, count, 0);
        if (sent < 0) {
            perror("send error");
            break;
        }
        printf("Sent: %s (count: %zd)\n", buffer, sent);
    }
    
    close(clientfd);
    printf("Connection closed\n");
}

// 多线程并发模式
void run_multi_thread(int sockfd)
{
    printf("Running in multi-threaded mode\n");
    
    while (1) {
        struct sockaddr_in clientaddr;
        socklen_t clientlen = sizeof(clientaddr);
        
        // 接受客户端连接
        int clientfd = accept(sockfd, (struct sockaddr *)&clientaddr, &clientlen);
        if (clientfd < 0) {
            perror("accept error");
            continue;
        }
        
        printf("New client connected: %d\n", clientfd);
        
        // 动态分配内存存储clientfd，避免竞态条件
        int *pclientfd = (int *)malloc(sizeof(int));
        if (pclientfd == NULL) {
            perror("malloc error");
            close(clientfd);
            continue;
        }
        *pclientfd = clientfd;
        
        // 创建线程处理客户端连接
        pthread_t thid;
        if (pthread_create(&thid, NULL, client_thread, pclientfd) != 0) {
            perror("pthread_create error");
            free(pclientfd);
            close(clientfd);
            continue;
        }
        
        // 分离线程，防止主线程等待
        pthread_detach(thid);
    }
}

// select多路复用模式
void run_select(int sockfd)
{
    printf("Running in select mode\n");
    
    fd_set read_fds, temp_fds;
    FD_ZERO(&read_fds);
    FD_SET(sockfd, &read_fds);
    int max_fd = sockfd;
    
    while (1) {
        temp_fds = read_fds; // 复制文件描述符集
        
        // 等待事件发生
        int nready = select(max_fd + 1, &temp_fds, NULL, NULL, NULL);
        if (nready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("select error");
            break;
        }
        
        // 处理新连接
        if (FD_ISSET(sockfd, &temp_fds)) {
            struct sockaddr_in clientaddr;
            socklen_t clientlen = sizeof(clientaddr);
            int clientfd = accept(sockfd, (struct sockaddr *)&clientaddr, &clientlen);
            if (clientfd < 0) {
                perror("accept error");
                continue;
            }
            
            printf("New client connected: %d\n", clientfd);
            FD_SET(clientfd, &read_fds);
            
            if (clientfd > max_fd) {
                max_fd = clientfd;
            }
            
            if (--nready <= 0) {
                continue; // 没有更多事件需要处理
            }
        }
        
        // 处理客户端数据
        for (int fd = 0; fd <= max_fd && nready > 0; fd++) {
            if (fd != sockfd && FD_ISSET(fd, &temp_fds)) {
                char buffer[MAX_BUF] = {0};
                ssize_t count = recv(fd, buffer, MAX_BUF, 0);
                
                if (count == 0) {
                    printf("Client %d disconnected\n", fd);
                    close(fd);
                    FD_CLR(fd, &read_fds);
                    if (fd == max_fd) {
                        // 更新max_fd
                        while (max_fd > 0 && !FD_ISSET(max_fd, &read_fds)) {
                            max_fd--;
                        }
                    }
                } else if (count < 0) {
                    perror("recv error");
                    close(fd);
                    FD_CLR(fd, &read_fds);
                    if (fd == max_fd) {
                        while (max_fd > 0 && !FD_ISSET(max_fd, &read_fds)) {
                            max_fd--;
                        }
                    }
                } else {
                    buffer[count] = '\0';
                    printf("Received from client %d: %s (count: %zd)\n", fd, buffer, count);
                    
                    // 发送数据回客户端
                    ssize_t sent = send(fd, buffer, count, 0);
                    if (sent < 0) {
                        perror("send error");
                        close(fd);
                        FD_CLR(fd, &read_fds);
                        if (fd == max_fd) {
                            while (max_fd > 0 && !FD_ISSET(max_fd, &read_fds)) {
                                max_fd--;
                            }
                        }
                    }
                    printf("Sent to client %d: %s (count: %zd)\n", fd, buffer, sent);
                }
                
                nready--;
            }
        }
    }
}

// poll多路复用模式
void run_poll(int sockfd)
{
    printf("Running in poll mode\n");
    
    struct pollfd fds[MAX_EVENTS];
    int nfds = 1;
    
    // 初始化监听套接字
    fds[0].fd = sockfd;
    fds[0].events = POLLIN;
    
    while (1) {
        // 等待事件发生
        int nready = poll(fds, nfds, -1);
        if (nready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll error");
            break;
        }
        
        // 处理新连接
        if (fds[0].revents & POLLIN) {
            struct sockaddr_in clientaddr;
            socklen_t clientlen = sizeof(clientaddr);
            int clientfd = accept(sockfd, (struct sockaddr *)&clientaddr, &clientlen);
            if (clientfd < 0) {
                perror("accept error");
                continue;
            }
            
            printf("New client connected: %d\n", clientfd);
            
            // 添加新客户端到pollfd数组
            if (nfds < MAX_EVENTS) {
                fds[nfds].fd = clientfd;
                fds[nfds].events = POLLIN;
                nfds++;
            } else {
                fprintf(stderr, "Too many clients, closing connection\n");
                close(clientfd);
            }
            
            if (--nready <= 0) {
                continue;
            }
        }
        
        // 处理客户端数据
        for (int i = 1; i < nfds && nready > 0; i++) {
            if (fds[i].revents & POLLIN) {
                char buffer[MAX_BUF] = {0};
                ssize_t count = recv(fds[i].fd, buffer, MAX_BUF, 0);
                
                if (count == 0) {
                    printf("Client %d disconnected\n", fds[i].fd);
                    close(fds[i].fd);
                    // 从数组中移除客户端
                    fds[i] = fds[nfds - 1];
                    nfds--;
                    i--; // 重新检查当前位置
                } else if (count < 0) {
                    perror("recv error");
                    close(fds[i].fd);
                    fds[i] = fds[nfds - 1];
                    nfds--;
                    i--;
                } else {
                    buffer[count] = '\0';
                    printf("Received from client %d: %s (count: %zd)\n", fds[i].fd, buffer, count);
                    
                    // 发送数据回客户端
                    ssize_t sent = send(fds[i].fd, buffer, count, 0);
                    if (sent < 0) {
                        perror("send error");
                        close(fds[i].fd);
                        fds[i] = fds[nfds - 1];
                        nfds--;
                        i--;
                    } else {
                        printf("Sent to client %d: %s (count: %zd)\n", fds[i].fd, buffer, sent);
                    }
                }
                
                nready--;
            }
        }
    }
}

// epoll多路复用模式（Linux特有）
void run_epoll(int sockfd)
{
    printf("Running in epoll mode\n");
    
    // 创建epoll实例
    int epollfd = epoll_create1(0);
    if (epollfd < 0) {
        perror("epoll_create1 error");
        return;
    }
    
    // 添加监听套接字到epoll
    struct epoll_event event;
    event.events = EPOLLIN | EPOLLET; // 边缘触发
    event.data.fd = sockfd;
    
    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, sockfd, &event) < 0) {
        perror("epoll_ctl add sockfd error");
        close(epollfd);
        return;
    }
    
    struct epoll_event events[MAX_EVENTS];
    
    while (1) {
        // 等待事件发生
        int nready = epoll_wait(epollfd, events, MAX_EVENTS, -1);
        if (nready < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("epoll_wait error");
            break;
        }
        
        for (int i = 0; i < nready; i++) {
            // 处理新连接
            if (events[i].data.fd == sockfd) {
                while (1) {
                    struct sockaddr_in clientaddr;
                    socklen_t clientlen = sizeof(clientaddr);
                    int clientfd = accept(sockfd, (struct sockaddr *)&clientaddr, &clientlen);
                    if (clientfd < 0) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            break; // 没有更多连接
                        }
                        perror("accept error");
                        break;
                    }
                    
                    printf("New client connected: %d\n", clientfd);
                    
                    // 设置客户端套接字为非阻塞
                    int flags = fcntl(clientfd, F_GETFL, 0);
                    if (flags < 0) {
                        perror("fcntl F_GETFL error");
                        close(clientfd);
                        continue;
                    }
                    
                    if (fcntl(clientfd, F_SETFL, flags | O_NONBLOCK) < 0) {
                        perror("fcntl F_SETFL error");
                        close(clientfd);
                        continue;
                    }
                    
                    // 添加客户端到epoll
                    event.events = EPOLLIN | EPOLLET;
                    event.data.fd = clientfd;
                    
                    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, clientfd, &event) < 0) {
                        perror("epoll_ctl add clientfd error");
                        close(clientfd);
                        continue;
                    }
                }
            } 
            // 处理客户端数据（边缘触发模式需要循环读取）
            else if (events[i].events & EPOLLIN) {
                int clientfd = events[i].data.fd;
                char buffer[MAX_BUF];
                
                while (1) {
                    ssize_t count = recv(clientfd, buffer, MAX_BUF, 0);
                    if (count == 0) {
                        printf("Client %d disconnected\n", clientfd);
                        epoll_ctl(epollfd, EPOLL_CTL_DEL, clientfd, NULL);
                        close(clientfd);
                        break;
                    } else if (count < 0) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            break; // 没有更多数据
                        }
                        perror("recv error");
                        epoll_ctl(epollfd, EPOLL_CTL_DEL, clientfd, NULL);
                        close(clientfd);
                        break;
                    }
                    
                    buffer[count] = '\0';
                    printf("Received from client %d: %s (count: %zd)\n", clientfd, buffer, count);
                    
                    // 发送数据回客户端
                    ssize_t sent = send(clientfd, buffer, count, 0);
                    if (sent < 0) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            // 非阻塞模式下发送缓冲区满，需要处理
                            // 此处简化处理，直接忽略
                            break;
                        }
                        perror("send error");
                        epoll_ctl(epollfd, EPOLL_CTL_DEL, clientfd, NULL);
                        close(clientfd);
                        break;
                    }
                    printf("Sent to client %d: %s (count: %zd)\n", clientfd, buffer, sent);
                }
            }
        }
    }
    
    close(epollfd);
}

int main()
{
    // 初始化服务器
    int sockfd = init_server();
    if (sockfd < 0) {
        return EXIT_FAILURE;
    }
    
    // 选择要运行的I/O模型
    // 取消注释对应的#define来启用相应的模型
    
    // #define USE_SINGLE_THREAD
    // #define USE_MULTI_THREAD
    // #define USE_SELECT
    // #define USE_POLL
    #define USE_EPOLL
    
    #ifdef USE_SINGLE_THREAD
        run_single_thread(sockfd);
    #elif defined(USE_MULTI_THREAD)
        run_multi_thread(sockfd);
    #elif defined(USE_SELECT)
        run_select(sockfd);
    #elif defined(USE_POLL)
        run_poll(sockfd);
    #elif defined(USE_EPOLL)
        run_epoll(sockfd);
    #else
        fprintf(stderr, "No I/O model selected! Please define one of the USE_* macros.\n");
        fprintf(stderr, "Available options: USE_SINGLE_THREAD, USE_MULTI_THREAD, USE_SELECT, USE_POLL, USE_EPOLL\n");
    #endif
    
    // 关闭服务器套接字
    close(sockfd);
    printf("Server closed\n");
    
    return EXIT_SUCCESS;
}