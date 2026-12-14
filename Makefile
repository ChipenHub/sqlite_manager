CPPFLAGS += -I./sqlite

main: main.o
	$(CC) $(LDFLAGS) main.o $(LDLIBS) -o $@

main.o: main.c sqlite/sqlite3.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
