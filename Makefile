CPPFLAGS += -I./sqlite

main: main.o sqlite/sqlite3.o
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

main.o: main.c sqlite/sqlite3.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

sqlite/sqlite3.o: sqlite/sqlite3.c sqlite/sqlite3.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
