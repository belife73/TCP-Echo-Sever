# Makefile for multi-io project

# Compiler settings
CC = gcc
CFLAGS = -Wall -Wextra -pedantic -Werror
LDFLAGS = -lpthread

# Directory structure
INCLUDE_DIR = include
SRC_DIR = src
BUILD_DIR = build

# Source files
LOGGER_SRC = $(SRC_DIR)/logger.c
REACTOR_SRC = $(SRC_DIR)/reactor.c
MULTI_CLIENT_SRC = $(SRC_DIR)/mul_port_client_epoll.c
MULTI_IO_SRC = $(SRC_DIR)/multi-io.c
WEBSERVER_SRC = $(SRC_DIR)/webserver.c

# Object files
LOGGER_OBJ = $(BUILD_DIR)/logger.o
REACTOR_OBJ = $(BUILD_DIR)/reactor.o
MULTI_CLIENT_OBJ = $(BUILD_DIR)/mul_port_client_epoll.o
MULTI_IO_OBJ = $(BUILD_DIR)/multi-io.o
WEBSERVER_OBJ = $(BUILD_DIR)/webserver.o

# Executables
REACTOR_EXEC = $(BUILD_DIR)/reactor
MULTI_CLIENT_EXEC = $(BUILD_DIR)/mul_port_client_epoll
MULTI_IO_EXEC = $(BUILD_DIR)/multi-io
WEBSERVER_EXEC = $(BUILD_DIR)/webserver

# Default target
all: $(BUILD_DIR) $(REACTOR_EXEC) $(MULTI_CLIENT_EXEC) $(MULTI_IO_EXEC)

# Create build directory if it doesn't exist
$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

# Compile logger object
$(LOGGER_OBJ): $(LOGGER_SRC)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Compile reactor object
$(REACTOR_OBJ): $(REACTOR_SRC)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Compile multi-port client object
$(MULTI_CLIENT_OBJ): $(MULTI_CLIENT_SRC)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Compile multi-io object
$(MULTI_IO_OBJ): $(MULTI_IO_SRC)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Compile webserver object
$(WEBSERVER_OBJ): $(WEBSERVER_SRC)
	$(CC) $(CFLAGS) -I$(INCLUDE_DIR) -c $< -o $@

# Link reactor executable
$(REACTOR_EXEC): $(REACTOR_OBJ) $(LOGGER_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

# Link multi-port client executable
$(MULTI_CLIENT_EXEC): $(MULTI_CLIENT_OBJ) $(LOGGER_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

# Link multi-io executable
$(MULTI_IO_EXEC): $(MULTI_IO_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

# Link webserver executable
$(WEBSERVER_EXEC): $(WEBSERVER_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

# Clean up
clean:
	@rm -f $(BUILD_DIR)/*.o

# Clean all
clean-all:
	@rm -rf $(BUILD_DIR)

# Phony targets
.PHONY: all clean clean-all
