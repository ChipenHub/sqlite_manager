#include <stdio.h>
#include <sqlite3.h>
#include <stdlib.h>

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

int mngr_print(void *NotUsed, int argc, char **argv, char **azColName) {
    int i;
    for(i = 0; i < argc; i++) {
        printf("%s = %s\n", azColName[i], argv[i] ? argv[i] : "NULL");
    }
    printf("\n");
    return 0;
}

int mngr_create_database(const char* location, int *rc, sqlite3 **db, int (*callback)(void*, int, char**, char**), char** zErrMsg) {
    char *sql = \
                "CREATE TABLE students ( \
                id INTEGER PRIMARY KEY, \
                name TEXT NOT NULL, \
                grade INTEGER)";

    *rc = sqlite3_exec(*db, sql, callback, 0, zErrMsg);
    return 0;
}



int main() {
    sqlite3 *db;

    char *zErrMsg = 0;
    int rc;

    char *database = "./database/student.db";
    rc = sqlite3_open(database, &db);

    if(!rc){
        fprintf(stderr, "Can't open database: %s\n", sqlite3_errmsg(db));
        printf("create a new database?(Y/n) > ");
        char choice = getchar();
        switch (choice) {
            case '\n':
            case 'y':
            case 'Y': {
                          int ret = mngr_create_database(database, &rc, &db, mngr_print, &zErrMsg);
                          if (ret == 0) printf("Create successed!\n");
                          break;
                      }
            case 'n':
                      fprintf(stderr, "Leaving...\n");
                      goto fail;
                break;
            default:
                fprintf(stderr, "Invalid input.\n");
                goto fail;
                break;
        }

    }
//
    //if( rc!=SQLITE_OK ) {
        //fprintf(stderr, "SQL error: %s\n", zErrMsg);
        //sqlite3_free(zErrMsg);
    //}
    //sqlite3_close(db);
//
    //do {
        //printf("menu:\n0: create new class\n1: add a new student to any class\n-1: exit\n");
        //printf("what do you want to do? > ");
        //int choice = -1;
        //scanf("%d", &choice);
//
        //switch (choice) {
            //case 0:
                //create_new_class(sqlite);
                //break;
            //case 1:
                //// add_student_to();
            //case -1:
                //OK = 0;
//
            //default:
                //printf("reply numbers in 0, 1\n");
        //}
    //} while (OK);
//
    printf("leaving...");

    return 0;

fail:
    sqlite3_close(db);
    return(1);
}
