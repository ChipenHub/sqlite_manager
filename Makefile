CPPFLAGS += -I./sqlite
CFLAGS += -std=c23
BUILD_DIR = build

$(BUILD_DIR)/main: $(BUILD_DIR)/main.o $(BUILD_DIR)/sqlite/sqlite3.o
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD_DIR)/main.o: main.c sqlite/sqlite3.h
	mkdir -p $(BUILD_DIR)/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/sqlite/sqlite3.o: sqlite/sqlite3.c sqlite/sqlite3.h
	mkdir -p $(BUILD_DIR)/sqlite/
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
