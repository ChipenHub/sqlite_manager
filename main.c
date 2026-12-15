#include <stdio.h>
#include <sqlite3.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>

//int create_new_class(const Sqlite3 *sqlite) {
//    char *sql = \
//                "CREATE TABLE students ( \
//                id INTEGER PRIMARY KEY, \
//                name TEXT NOT NULL, \
//                grade INTEGER)";
//    
//    return 0;
//
//fail:
//    return 1;
//}

int mngr_check_error(char *msg, int ret, sqlite3 *db) {
    if (ret) {
        fprintf(stderr, "%s", msg);
        fprintf(stderr, ": %s\n", sqlite3_errmsg(db));
    }

    return ret;
}

int mngr_print(void *NotUsed, int argc, char **argv, char **azColName) {
    int i;
    for(i = 0; i < argc; i++) {
        printf("%s = %s\n", azColName[i], argv[i] ? argv[i] : "NULL");
    }
    printf("\n");
    return 0;
}

int mngr_create_new_class(sqlite3 *db,
    int (*callback)(void*, int, char**, char**),
    char *class_name) {
    char buf[256];

    char* name_prefix =  "CREATE TABLE";
    char* sql = "(id INTEGER PRIMARY KEY, \
                 name TEXT NOT NULL, \
                 grade INTEGER)";

    snprintf(buf, sizeof buf, "%s %s %s", name_prefix, class_name, sql);
    return sqlite3_exec(db, buf, callback, 0, NULL);
}

int mngr_create_database(const char* database,
    sqlite3 **db) {
    mkdir("database", 0755);
    return sqlite3_open_v2(database,
            db,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
}

int main() {
    sqlite3 *db;

    char *zErrMsg = 0;
    int rc;
    char *database = "./database/student.db";

    rc = mngr_check_error( "Can't open database", sqlite3_open(database, &db), db);

    // Ask user whether to create a new database;
    if(rc){
        printf("create a new database?(Y/n) > ");
        char choice = getchar();
        switch (choice) {
            case '\n':
            case 'y':
            case 'Y': 
                rc = mngr_check_error("Create database failed", mngr_create_database(database, &db), db);
                if (!rc) printf("Create success\n");
                break;

            case 'n':
                printf("Leaving...\n");
                goto fail;
                break;
            default:
                printf("Invalid input.\n");
                goto fail;
                break;
        }

    }

    int OK = 1;
    // Menu
    do {
        printf("MENU:\n0: create new class\n1: add a new student to any class\n-1: exit\n");
        printf("what do you want to do? > ");
        int choice = -1;
        scanf("%d", &choice);

        switch (choice) {
            case 0: 
                char class_name[64];
                printf("Please enter the name of class you'd like to add(Enter to send)\n> "); 
                scanf("%s", class_name);
                rc = mngr_check_error("Create class failed",
                        mngr_create_new_class(db, mngr_print, class_name),
                        db);
                if (!rc) printf("Create success\n");
                if (rc)
                    break;
            case 1:
                // add_student_to();
                break;
            case -1:
                OK = 0;
                break;

            default:
                printf("reply numbers in 0, 1\n");
                break;
        }
    } while (OK);

    printf("leaving...");
    return 0;

fail:
    sqlite3_close(db);
    return(1);
}
