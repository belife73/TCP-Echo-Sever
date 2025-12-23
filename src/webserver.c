


#include <sys/socket.h>
#include <errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <stdarg.h>

#include <pthread.h>
#include <sys/poll.h>
#include <sys/epoll.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#define ENABLE_HTTP_RESPONSE	1

// 日志级别
#define LOG_LEVEL_DEBUG 0
#define LOG_LEVEL_INFO 1
#define LOG_LEVEL_WARN 2
#define LOG_LEVEL_ERROR 3

#define LOG_LEVEL LOG_LEVEL_INFO

// 日志函数
void log_message(int level, const char *format, ...) {
    if (level < LOG_LEVEL) {
        return;
    }
    
    time_t now;
    struct tm *tm_info;
    char time_str[20];
    
    time(&now);
    tm_info = localtime(&now);
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
    
    const char *level_str;
    switch (level) {
        case LOG_LEVEL_DEBUG:
            level_str = "DEBUG";
            break;
        case LOG_LEVEL_INFO:
            level_str = "INFO";
            break;
        case LOG_LEVEL_WARN:
            level_str = "WARN";
            break;
        case LOG_LEVEL_ERROR:
            level_str = "ERROR";
            break;
        default:
            level_str = "UNKNOWN";
            break;
    }
    
    va_list args;
    va_start(args, format);
    fprintf(stderr, "[%s] %s: ", time_str, level_str);
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}

// 错误处理宏
#define CHECK_ERROR(expr, msg) \
    do { \
        if (!(expr)) { \
            log_message(LOG_LEVEL_ERROR, "%s failed at line %d: %s (errno: %d, %s)", \
                       msg, __LINE__, #expr, errno, strerror(errno)); \
            return -1; \
        } \
    } while (0)

#define BUFFER_LENGTH		1024

// 事件类型定义
#define EVENT_TYPE_NONE     0x0000
#define EVENT_TYPE_READ     0x0001
#define EVENT_TYPE_WRITE    0x0002
#define EVENT_TYPE_ERROR    0x0004
#define EVENT_TYPE_TIMEOUT  0x0008

// 回调函数类型定义
typedef int (*event_callback_t)(int fd, int event_type, void *arg);

// listenfd
// EPOLLIN --> 
int accept_cb(int fd, int event_type, void *arg);
// clientfd
// 
int recv_cb(int fd, int event_type, void *arg);
int send_cb(int fd, int event_type, void *arg);

// 连接上下文结构
struct conn_item {
	int fd;
	
	char rbuffer[BUFFER_LENGTH];
	int rlen;
	char wbuffer[BUFFER_LENGTH];
	int wlen;

	char resource[BUFFER_LENGTH]; // /abc.html
    
    // 回调函数
    event_callback_t read_callback;
    event_callback_t write_callback;
    event_callback_t error_callback;
    event_callback_t timeout_callback;
    
    // 上下文参数
    void *callback_arg;
    
    // 超时相关
    time_t last_active_time;
    int timeout; // 超时时间，单位：秒
};

// reactor 结构
typedef struct {
    int epoll_fd;
    int max_events;
    struct epoll_event *events;
    struct conn_item *conn_list;
    int max_conns;
} reactor_t;

// 全局reactor实例
reactor_t g_reactor = {0};

// 初始化reactor
int reactor_init(int max_conns, int max_events);
// 启动reactor
int reactor_run();
// 停止reactor
int reactor_stop();
// 注册事件
int reactor_register_event(int fd, int event_type, event_callback_t callback, void *arg);
// 更新事件
int reactor_update_event(int fd, int event_type);
// 注销事件
int reactor_unregister_event(int fd);
// 设置超时
int reactor_set_timeout(int fd, int timeout);

// 全局reactor配置
#define MAX_CONNECTIONS 1024
#define MAX_EVENTS 1024
// 1000000


#if ENABLE_HTTP_RESPONSE

// 定义根目录
#define ROOT_DIR	"/root/multi-io/"

// HTTP状态码和对应描述
static const char *http_status_text(int status_code) {
    switch (status_code) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        default: return "Unknown Status";
    }
}

// 获取MIME类型
static const char *get_mime_type(const char *filename) {
    const char *ext = strrchr(filename, '.');
    if (!ext) {
        return "application/octet-stream";
    }
    
    if (strcmp(ext, ".html") == 0 || strcmp(ext, ".htm") == 0) {
        return "text/html";
    } else if (strcmp(ext, ".css") == 0) {
        return "text/css";
    } else if (strcmp(ext, ".js") == 0) {
        return "text/javascript";
    } else if (strcmp(ext, ".jpg") == 0 || strcmp(ext, ".jpeg") == 0) {
        return "image/jpeg";
    } else if (strcmp(ext, ".png") == 0) {
        return "image/png";
    } else if (strcmp(ext, ".gif") == 0) {
        return "image/gif";
    } else if (strcmp(ext, ".txt") == 0) {
        return "text/plain";
    } else {
        return "application/octet-stream";
    }
}

// HTTP错误响应
int http_error_response(struct conn_item *conn, int status_code, const char *message) {
    const char *status_text = http_status_text(status_code);
    
    // 构建错误页面
    char html_body[BUFFER_LENGTH] = {0};
    const char *error_page_fmt = 
        "<html><head><title>%d %s</title></head><body><h1>%d %s</h1><p>%s</p></body></html>\r\n\r\n";
    
    // 格式化HTML响应体
    int body_len = snprintf(html_body, BUFFER_LENGTH, error_page_fmt, 
                           status_code, status_text, status_code, status_text, message);
    
    // 构建完整响应
    conn->wlen = snprintf(conn->wbuffer, BUFFER_LENGTH, 
        "HTTP/1.1 %d %s\r\n" 
        "Content-Type: text/html\r\n" 
        "Content-Length: %d\r\n" 
        "Connection: close\r\n" 
        "Date: %s\r\n\r\n" 
        "%s", 
        status_code, status_text, body_len, 
        "Sat, 06 Aug 2023 13:16:46 GMT",  // 简化处理，实际应生成当前时间
        html_body);
    
    return conn->wlen;
}

// HTTP文件响应
int http_file_response(struct conn_item *conn) {
    char filepath[BUFFER_LENGTH] = {0};
    
    // 构建完整文件路径
    snprintf(filepath, BUFFER_LENGTH, "%s%s", ROOT_DIR, conn->resource);
    log_message(LOG_LEVEL_DEBUG, "Trying to open file: %s", filepath);
    
    // 尝试打开文件
    int filefd = open(filepath, O_RDONLY);
    if (filefd < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to open file %s: %s", filepath, strerror(errno));
        return http_error_response(conn, 404, "File Not Found");
    }
    
    // 获取文件信息
    struct stat stat_buf;
    if (fstat(filefd, &stat_buf) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to stat file %s: %s", filepath, strerror(errno));
        close(filefd);
        return http_error_response(conn, 500, "Internal Server Error");
    }
    
    // 确保是普通文件
    if (!S_ISREG(stat_buf.st_mode)) {
        log_message(LOG_LEVEL_ERROR, "%s is not a regular file", filepath);
        close(filefd);
        return http_error_response(conn, 403, "Forbidden");
    }
    
    // 读取文件内容
    int read_len = read(filefd, conn->wbuffer + conn->wlen, BUFFER_LENGTH - conn->wlen);
    if (read_len < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to read file %s: %s", filepath, strerror(errno));
        close(filefd);
        return http_error_response(conn, 500, "Internal Server Error");
    }
    close(filefd);
    
    // 构建响应头
    const char *mime_type = get_mime_type(conn->resource);
    int header_len = snprintf(conn->wbuffer, BUFFER_LENGTH - read_len, 
        "HTTP/1.1 200 OK\r\n" 
        "Content-Type: %s\r\n" 
        "Content-Length: %ld\r\n" 
        "Connection: close\r\n" 
        "Date: %s\r\n\r\n", 
        mime_type, stat_buf.st_size, 
        "Sat, 06 Aug 2023 13:16:46 GMT");  // 简化处理，实际应生成当前时间
    
    conn->wlen = header_len + read_len;
    
    log_message(LOG_LEVEL_DEBUG, "File response: %s, size: %ld bytes, mime: %s", 
               conn->resource, stat_buf.st_size, mime_type);
    
    return conn->wlen;
}

// HTTP请求处理（已由parse_http_request替代）
int http_request(struct conn_item *conn) {
    return 0;
}

// 主HTTP响应生成函数
int http_response(struct conn_item *conn, int status_code, const char *message) {
    if (status_code != 200) {
        // 错误响应
        return http_error_response(conn, status_code, message);
    } else {
        // 文件响应
        return http_file_response(conn);
    }
}

#endif




int set_event(int fd, int event, int flag) {
    struct epoll_event ev;
    ev.events = event;
    ev.data.fd = fd;
    
    int ret;
    if (flag) { // add event
        ret = epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
        if (ret < 0) {
            log_message(LOG_LEVEL_ERROR, "epoll_ctl ADD failed for fd %d, event %d: %s", 
                       fd, event, strerror(errno));
            return ret;
        }
        log_message(LOG_LEVEL_DEBUG, "Added event %d for fd %d", event, fd);
    } else { // modify event
        ret = epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev);
        if (ret < 0) {
            log_message(LOG_LEVEL_ERROR, "epoll_ctl MOD failed for fd %d, event %d: %s", 
                       fd, event, strerror(errno));
            return ret;
        }
        log_message(LOG_LEVEL_DEBUG, "Modified event %d for fd %d", event, fd);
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
    memset(connlist[clientfd].resource, 0, BUFFER_LENGTH);
    
    connlist[clientfd].recv_t.recv_callback = recv_cb;
    connlist[clientfd].send_callback = send_cb;

    return clientfd;
}

// HTTP请求解析函数
int parse_http_request(struct conn_item *conn) {
    char *buffer = conn->rbuffer;
    int len = conn->rlen;
    
    // 查找请求行结束位置
    char *crlf = strstr(buffer, "\r\n");
    if (!crlf) {
        // 没有完整的请求行
        return 0;
    }
    
    // 解析请求行：GET /resource HTTP/1.1
    char method[16] = {0};
    char path[BUFFER_LENGTH] = {0};
    char version[16] = {0};
    
    int ret = sscanf(buffer, "%15s %1023s %15s", method, path, version);
    if (ret < 2) {
        log_message(LOG_LEVEL_ERROR, "Invalid HTTP request: %.*s", len, buffer);
        return -1;
    }
    
    log_message(LOG_LEVEL_DEBUG, "HTTP Request: method=%s, path=%s, version=%s", 
               method, path, version);
    
    // 目前只支持GET请求
    if (strcasecmp(method, "GET") != 0) {
        log_message(LOG_LEVEL_WARN, "Unsupported HTTP method: %s", method);
        return -1;
    }
    
    // 处理路径
    if (strcmp(path, "/") == 0) {
        strcpy(conn->resource, "/index.html");
    } else {
        strncpy(conn->resource, path, BUFFER_LENGTH-1);
    }
    
    return 1;
}

int recv_cb(int fd) { // fd --> EPOLLIN
    struct conn_item *conn = &connlist[fd];
    char *buffer = conn->rbuffer;
    int idx = conn->rlen;
    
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
    
    conn->rlen += count;
    log_message(LOG_LEVEL_DEBUG, "Received %d bytes from fd %d, total %d bytes", 
               count, fd, conn->rlen);
    
    // 解析HTTP请求
    int parse_result = parse_http_request(conn);
    if (parse_result < 0) {
        // 解析失败，返回400 Bad Request
        http_response(conn, 400, "Bad Request");
    } else if (parse_result == 1) {
        // 解析成功，生成响应
        http_response(conn, 200, "OK");
    } else {
        // 未完整解析，继续等待数据
        return count;
    }

    // 设置为写事件，准备发送响应
    if (set_event(fd, EPOLLOUT, 0) < 0) {
        goto cleanup;
    }

    return count;
    
cleanup:
    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
    return -1;
}

int send_cb(int fd) {
    struct conn_item *conn = &connlist[fd];
    char *buffer = conn->wbuffer;
    int len = conn->wlen;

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

    // 简化处理：发送完成后关闭连接
    // 在实际应用中，应该处理部分发送的情况
    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
    
    return count;
    
cleanup:
    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
    return -1;
}

// 初始化服务器监听socket
int init_server_socket(int port) {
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
    // 初始化服务器socket
    int sockfd = init_server_socket(2048);
    if (sockfd < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to initialize server socket");
        return -1;
    }

    // 初始化连接列表
    memset(connlist, 0, sizeof(connlist));
    connlist[sockfd].fd = sockfd;
    connlist[sockfd].recv_t.accept_callback = accept_cb;

    // 创建epoll实例
    epfd = epoll_create(1); // int size
    if (epfd < 0) {
        log_message(LOG_LEVEL_ERROR, "epoll_create failed: %s", strerror(errno));
        close(sockfd);
        return -1;
    }
    log_message(LOG_LEVEL_INFO, "Created epoll instance with fd %d", epfd);
    
    // 添加监听socket到epoll
    if (set_event(sockfd, EPOLLIN, 1) < 0) {
        log_message(LOG_LEVEL_ERROR, "Failed to add sockfd to epoll");
        close(epfd);
        close(sockfd);
        return -1;
    }

    struct epoll_event events[1024] = {0};
    log_message(LOG_LEVEL_INFO, "Server started successfully, waiting for connections...");
    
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
            } else if (events[i].events & EPOLLOUT) { // 可写事件
                log_message(LOG_LEVEL_DEBUG, "EPOLLOUT event for fd %d", connfd);
                int count = connlist[connfd].send_callback(connfd);
            }
        }
    }

    // 清理资源
    close(epfd);
    close(sockfd);
    log_message(LOG_LEVEL_INFO, "Server stopped");
    
    return 0;
}

// C1000K --> 


