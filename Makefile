CPPFLAGS += -I./sqlite/ -I./libevent/include/ -I./libevent/build/include
LIBEVENT_LIB_DIR = libevent/build/lib
LDFLAGS += -L./$(LIBEVENT_LIB_DIR)
ifeq ($(shell uname -s),Darwin)
LDFLAGS += -Wl,-rpath,@loader_path/../$(LIBEVENT_LIB_DIR)
else ifeq ($(shell uname -s),Linux)
LDFLAGS += -Wl,-rpath,'$$ORIGIN/../$(LIBEVENT_LIB_DIR)'
endif
LDLIBS += -levent_extra -levent_core
CFLAGS += -std=c23
BUILD_DIR = build

$(BUILD_DIR)/main: $(BUILD_DIR)/main.o $(BUILD_DIR)/sqlite/sqlite3.o Makefile
	$(CC) $(LDFLAGS) $(filter %.o,$^) $(LDLIBS) -o $@

$(BUILD_DIR)/main.o: main.c sqlite/sqlite3.h
	mkdir -p $(BUILD_DIR)/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/sqlite/sqlite3.o: sqlite/sqlite3.c sqlite/sqlite3.h
	mkdir -p $(BUILD_DIR)/sqlite/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
