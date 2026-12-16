CPPFLAGS += -I./sqlite/ -I./libevent/include/ -I./libevent/build/include
LIBEVENT_LIB_DIR = libevent/build/lib
LDFLAGS += -L./$(LIBEVENT_LIB_DIR)
ifeq ($(shell uname -s),Darwin)
LDFLAGS += -Wl,-rpath,@loader_path/../$(LIBEVENT_LIB_DIR)
ifndef OPENSSL_PREFIX
OPENSSL_PREFIX := $(shell if brew_path=$$(command -v brew); then "$$brew_path" --prefix openssl@3; fi)
endif
ifneq ($(strip $(OPENSSL_PREFIX)),)
CPPFLAGS += -I$(OPENSSL_PREFIX)/include
LDFLAGS += -L$(OPENSSL_PREFIX)/lib
endif
else ifeq ($(shell uname -s),Linux)
LDFLAGS += -Wl,-rpath,'$$ORIGIN/../$(LIBEVENT_LIB_DIR)'
endif
LDLIBS += -levent_extra -levent_core -lcrypto
CFLAGS += -std=c23
BUILD_DIR = build

$(BUILD_DIR)/main: $(BUILD_DIR)/main.o $(BUILD_DIR)/manager.o $(BUILD_DIR)/sqlite/sqlite3.o Makefile
	$(CC) $(LDFLAGS) $(filter %.o,$^) $(LDLIBS) -o $@

$(BUILD_DIR)/main.o: main.c manager.h schema.h sqlite/sqlite3.h Makefile
	mkdir -p $(BUILD_DIR)/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/manager.o: manager.c manager.h sqlite/sqlite3.h Makefile
	mkdir -p $(BUILD_DIR)/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/sqlite/sqlite3.o: sqlite/sqlite3.c sqlite/sqlite3.h
	mkdir -p $(BUILD_DIR)/sqlite/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

PYTHON ?= python3
.PHONY: test
test: $(BUILD_DIR)/main
	$(PYTHON) tests/smoke.py
