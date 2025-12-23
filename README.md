# Multi-I/O TCP Server Suite

这是一个用C语言编写的TCP服务器集合，演示了多种网络编程模型和I/O多路复用技术的实现。

## 项目概述

该项目包含多个TCP服务器实现，展示了不同的网络编程模型和I/O多路复用技术。每个服务器程序都有其特定的设计目标和应用场景，适合作为网络编程学习的参考资料。

## 包含的程序

### 1. multi-io - 多种I/O模型演示服务器
**用途**：演示不同I/O多路复用技术的实现
**功能**：基本的TCP回声服务器，接收客户端连接并将客户端发送的数据原样返回
**支持的I/O模型**：
- 单线程单连接处理
- 多线程并发处理
- select 多路复用
- poll 多路复用
- epoll 多路复用（默认启用，边缘触发模式）

### 2. reactor - 反应堆模式多端口服务器
**用途**：演示反应堆设计模式的实现
**功能**：同时监听20个端口（2049-2068）的TCP回声服务器
**特点**：
- 使用epoll实现高效事件驱动
- 支持大量并发连接
- 模块化设计，易于扩展

### 3. mul_port_client_epoll - 多端口客户端
**用途**：测试多端口服务器的客户端程序
**功能**：同时连接多个端口的TCP客户端
**特点**：
- 使用epoll管理多个客户端连接
- 支持并发连接和数据传输

### 4. webserver - 简易Web服务器
**用途**：演示基本的HTTP服务器实现
**功能**：提供静态文件服务的简易Web服务器
**特点**：
- 支持HTTP GET请求
- 基本的静态文件处理
- 使用多线程或I/O多路复用技术

## 技术栈

- **编程语言**：C
- **网络编程**：Socket API
- **I/O多路复用**：select, poll, epoll
- **多线程**：pthread库
- **构建工具**：Makefile
- **日志系统**：自定义日志库

## 目录结构

```
multi-io/
├── include/          # 头文件目录
│   └── logger.h      # 日志系统头文件
├── src/              # 源代码目录
│   ├── logger.c      # 日志系统实现
│   ├── mul_port_client_epoll.c  # 多端口客户端实现
│   ├── multi-io.c    # 多种I/O模型演示服务器实现
│   ├── reactor.c     # 反应堆模式服务器实现
│   └── webserver.c   # Web服务器实现
├── build/            # 编译输出目录
├── Server/           # 服务器可执行文件目录
├── Makefile          # 项目构建文件
└── README.md         # 项目说明文档
```

## 编译运行

### 编译

使用Makefile编译整个项目：

```bash
make all
```

编译完成后，可执行文件将生成在`build/`目录下。

### 运行

#### 1. 运行 multi-io 服务器

```bash
./build/multi-io
```

服务器将在2048端口监听客户端连接。

#### 2. 运行 reactor 服务器

```bash
./build/reactor
```

服务器将同时监听20个端口（2049-2068）。

#### 3. 运行 mul_port_client_epoll 客户端

```bash
./build/mul_port_client_epoll
```

客户端将连接到指定的服务器端口。

#### 4. 运行 webserver 服务器

```bash
./build/webserver
```

Web服务器将在默认端口监听HTTP请求。

### 测试

使用telnet或nc命令测试服务器：

```bash
# 测试 multi-io 服务器
echo "hello world" | nc localhost 2048

# 测试 reactor 服务器
echo "hello reactor" | nc localhost 2049

# 使用telnet交互测试
telnet localhost 2048
```

## 代码结构与设计

### 1. 日志系统

项目包含一个简单的日志系统，支持不同级别的日志输出：
- DEBUG：调试信息
- INFO：普通信息
- WARN：警告信息
- ERROR：错误信息

日志系统使用宏定义简化错误处理，提高代码可读性。

### 2. I/O多路复用技术对比

| 技术 | 特点 | 适用场景 |
|------|------|----------|
| 单线程单连接 | 简单直观，无法处理并发 | 学习演示 |
| 多线程 | 可处理并发，线程开销大 | 连接数较少的场景 |
| select | 跨平台，性能随FD数量下降 | 跨平台需求，FD数量少 |
| poll | 无FD数量限制，需遍历所有FD | 无跨平台需求，FD数量中等 |
| epoll | 高效事件驱动，支持大量FD | Linux平台，高并发场景 |

### 3. 反应堆设计模式

reactor服务器实现了经典的反应堆设计模式：
- 事件分离器（Event Demultiplexer）：使用epoll实现
- 事件处理器（Event Handler）：处理不同类型的事件
- 反应器（Reactor）：调度事件处理器

## 切换I/O模型（仅multi-io程序）

在`multi-io.c`文件中，使用条件编译（#define）来选择要使用的I/O模型：

```c
// 取消注释对应的#define来启用相应的模型

// #define USE_SINGLE_THREAD
// #define USE_MULTI_THREAD
// #define USE_SELECT
// #define USE_POLL
#define USE_EPOLL
```

## 性能特点

- **multi-io**：根据选择的I/O模型，性能从低到高变化
- **reactor**：高效处理大量并发连接，适合高负载场景
- **mul_port_client_epoll**：高效管理多个客户端连接
- **webserver**：基本的Web服务器功能，适合学习HTTP协议

## 适用场景

1. **学习网络编程**：了解不同的网络编程模型和I/O多路复用技术
2. **性能测试**：比较不同I/O模型在不同场景下的性能
3. **项目参考**：作为实际项目中网络服务器的设计参考
4. **教学演示**：用于网络编程课程的教学演示

## 扩展建议

1. 添加超时处理机制
2. 实现更复杂的协议处理
3. 添加配置文件支持
4. 实现SSL/TLS加密
5. 添加负载均衡功能
6. 实现更完善的日志系统
7. 添加监控和统计功能

## 编译选项

在Makefile中可以调整编译选项：

```makefile
# 编译器设置
CC = gcc
CFLAGS = -Wall -Wextra -pedantic -Werror
LDFLAGS = -lpthread
```

## 清理编译产物

```bash
# 清理目标文件
make clean

# 清理所有编译产物
make clean-all
```

## 注意事项

1. 该项目主要用于学习和演示，不建议直接用于生产环境
2. 生产环境中需要添加更多的错误处理和安全机制
3. epoll模式仅在Linux系统上可用
4. 编译时需要链接pthread库

## 许可证

MIT License

## 作者

[My Name(ayh)]
[Email(aoyuhang0707@qq.com)]
[My GitHub](https://github.com/belife73)
