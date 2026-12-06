CXX ?= g++
CXXFLAGS ?= -std=c++23 -O2 -Wall -Wextra -Werror -Iinclude
LDFLAGS ?=

CORE_SRCS := \
	src/fs_ops.cpp \
	src/fuzzy.cpp \
	src/viewer.cpp \
	src/git_status.cpp \
	src/bookmarks.cpp \
	src/terminal.cpp \
	src/ui.cpp

BUILD_DIR := build

ifeq ($(OS),Windows_NT)
	EXE := .exe
	LDFLAGS += -static -static-libgcc -static-libstdc++
	MKDIR_BUILD = if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)
	RM_RF = if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)
else
	EXE :=
	MKDIR_BUILD = mkdir -p $(BUILD_DIR)
	RM_RF = rm -rf $(BUILD_DIR)
endif

APP_BIN := $(BUILD_DIR)/commander-26$(EXE)
TEST_BIN := $(BUILD_DIR)/test_commander26$(EXE)

.PHONY: all build test release clean

all: build

build: $(APP_BIN)

$(APP_BIN): $(CORE_SRCS) src/main.cpp
	@$(MKDIR_BUILD)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) src/main.cpp -o $(APP_BIN) $(LDFLAGS)

$(TEST_BIN): $(CORE_SRCS) tests/test_commander26.cpp
	@$(MKDIR_BUILD)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_commander26.cpp -o $(TEST_BIN) $(LDFLAGS)

test: $(TEST_BIN)
	$(TEST_BIN)

release: $(CORE_SRCS) src/main.cpp
	@$(MKDIR_BUILD)
	$(CXX) $(CXXFLAGS) -s $(CORE_SRCS) src/main.cpp -o $(APP_BIN) $(LDFLAGS)

clean:
	@$(RM_RF)
