cmake_minimum_required(VERSION 3.10)

# 项目名称和版本
project(multi-io VERSION 1.0)

# 设置C标准
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED True)

# 包含头文件目录
include_directories(include)

# 设置构建输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/build)

# 添加可执行文件

# 1. reactor 可执行文件
add_executable(reactor src/reactor.c src/logger.c)
target_link_libraries(reactor pthread)

# 2. mul_port_client_epoll 可执行文件
add_executable(mul_port_client_epoll src/mul_port_client_epoll.c src/logger.c)
target_link_libraries(mul_port_client_epoll pthread)

# 3. multi-io 可执行文件
add_executable(multi-io src/multi-io.c)
target_link_libraries(multi-io pthread)

# 4. webserver 可执行文件
add_executable(webserver src/webserver.c)
target_link_libraries(webserver pthread)

# 设置编译选项
if(CMAKE_COMPILER_IS_GNUCC)
    target_compile_options(reactor PRIVATE -Wall -Wextra -pedantic -Werror)
    target_compile_options(mul_port_client_epoll PRIVATE -Wall -Wextra -pedantic -Werror)
    target_compile_options(multi-io PRIVATE -Wall -Wextra -pedantic -Werror)
    target_compile_options(webserver PRIVATE -Wall -Wextra -pedantic -Werror)
endif()

# 清理规则
add_custom_target(clean-all
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_BINARY_DIR}
    COMMENT "Cleaning all build files"
)
