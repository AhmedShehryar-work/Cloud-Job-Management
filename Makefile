CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
INCLUDES := -Isrc
SERVER_INCLUDES := $(INCLUDES) -isystem third_party
LDFLAGS := -pthread

BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
BIN_DIR := $(BUILD_DIR)/bin

FRONTEND_DIR := $(abspath frontend)
PORT ?= 8080
HOST ?= 127.0.0.1

CORE_SRCS := \
	src/structures/JobQueue.cpp \
	src/structures/MaxHeap.cpp \
	src/structures/HashTable.cpp \
	src/structures/JobHistory.cpp \
	src/core/Worker.cpp \
	src/core/CloudFlowManager.cpp

CORE_OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(CORE_SRCS))
APP_OBJS := $(CORE_OBJS) $(OBJ_DIR)/main.o $(OBJ_DIR)/server/ApiServer.o

APP_BIN := $(BIN_DIR)/cloudflow
TEST_BIN := $(BIN_DIR)/cloudflow_tests

.PHONY: all test run demo clean

all: $(APP_BIN) $(TEST_BIN)

$(APP_BIN): $(APP_OBJS) | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ $(LDFLAGS) -o $@

$(TEST_BIN): $(CORE_OBJS) src/tests/tests.cpp | $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) $^ -o $@

$(OBJ_DIR)/main.o: src/main.cpp | $(OBJ_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -DCLOUDFLOW_FRONTEND_DIR=\"$(FRONTEND_DIR)\" -c $< -o $@

$(OBJ_DIR)/server/ApiServer.o: src/server/ApiServer.cpp | $(OBJ_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(SERVER_INCLUDES) -c $< -o $@

$(OBJ_DIR)/%.o: src/%.cpp | $(OBJ_DIR)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(OBJ_DIR) $(BIN_DIR):
	@mkdir -p $@

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(APP_BIN)
	./$(APP_BIN) --host $(HOST) --port $(PORT)

demo: $(APP_BIN)
	./$(APP_BIN) --host $(HOST) --port $(PORT) --demo

clean:
	rm -rf $(BUILD_DIR)
