#include <stdio.h>
#include <sqlite3.h>
#include <stdlib.h>



typedef struct Sqlite {
    sqlite3 *db;
    sqlite3_stmt *stmt;
} Sqlite;

int create_new_class(const Sqlite *sqlite) {
    char *sql = \
                "CREATE TABLE students ( \
                id INTEGER PRIMARY KEY, \
                name TEXT NOT NULL, \
                grade INTEGER)";
    


    return 0;

fail:
    return 1;
}




int main() {
    Sqlite* sqlite = malloc(sizeof (size_t) * 2);
    sqlite->db = NULL;
    sqlite->stmt = NULL;

    int status = 1;
    int rc;

    rc = sqlite3_open_v2("./tables/students.db", &sqlite->db, SQLITE_OPEN_READWRITE, NULL);
    if (rc != SQLITE_OK)
        goto fail;
    int OK = 1;

    do {
        printf("menu:\n0: create new class\n1: add a new student to any class\n-1: exit\n");
        printf("what do you want to do? > ");
        int choice = -1;
        scanf("%d", &choice);

        switch (choice) {
            case 0:
                create_new_class(sqlite);
                break;
            case 1:
                // add_student_to();
            case -1:
                OK = 0;

            default:
                printf("reply numbers in 0, 1\n");
        }
    } while (OK);

    printf("leaving...");

fail:
    return 0;
}
