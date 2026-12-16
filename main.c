#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sqlite3.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>


sqlite3 *db;
int rc;
char *database = "./database/student.db";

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

int mngr_check_error(char *msg, int ret) {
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

int mngr_create_database(const char *database,
    sqlite3 **db) {
    mkdir("database", 0755);
    return sqlite3_open_v2(database,
            db,
            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
}

// 
// int mngr_create_new_class(sqlite3 *db,
//     int (*callback)(void*, int, char**, char**),
//     char *class_name) {
//     char buf[256];
// 
//     char *name_prefix =  "CREATE TABLE";
//     char *sql = "(id INTEGER PRIMARY KEY, \
//                  name TEXT NOT NULL, \
//                  grade INTEGER)";
// 
//     snprintf(buf, sizeof buf, "%s %s %s", name_prefix, class_name, sql);
//     return sqlite3_exec(db, buf, callback, 0, NULL);
// }
// 
// 

void mngr_get_classes(struct evhttp_request *req,
        void *arg) {
    char *sql = "select json_group_array(name order by name) "
        "from sqlite_schema "
        "where type = 'table' and name not glob 'sqlite_*'";

    sqlite3_stmt *stmt = NULL;
    struct evbuffer *body = NULL;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) !=
            SQLITE_OK ||
            sqlite3_step(stmt) != SQLITE_ROW) {
        fprintf(stderr, "List classes failed: %s\n", sqlite3_errmsg(db));
        goto fail;
    }

    const unsigned char *json = sqlite3_column_text(stmt, 0);
    fprintf(stdout, "%s", json);
    fflush(stdout);

    body = evbuffer_new();
    if (!body || !json ||
            evbuffer_add(body, json, sqlite3_column_bytes(stmt, 0)) < 0) {
        goto fail;
    }

    evhttp_add_header(evhttp_request_get_output_headers(req),
            "Content-Type", "application/json; charset=utf-8");
    evhttp_send_reply(req, 200, "OK", body);
    evbuffer_free(body);
    sqlite3_finalize(stmt);
    return;

fail:
    if (body) evbuffer_free(body);
    sqlite3_finalize(stmt);
    evhttp_send_error(req, 500, "Could not load classes");
    return;
}


static void root_cb(struct evhttp_request *req, void *arg) {
    (void)arg;
    struct evbuffer *body = evbuffer_new();
    if (!body) {
        fprintf(stderr, "Buffer new failed\n");
        return;
    }
    evhttp_add_header(evhttp_request_get_output_headers(req), "Content-Type", "text/html; charset=utf-8");

    int fd = open("public/index.html", O_RDONLY);
    if (fd < 0) {
        evhttp_send_error(req, 404, "Page not found");
        goto ret;
    }

    struct stat st;
    if (fstat(fd, &st) < 0) {
        evhttp_send_error(req, 500, "Can not read page");
        close(fd);
        goto ret;
    }

    evbuffer_add_file(body, fd, 0, st.st_size);
    evhttp_send_reply(req, 200, "OK", body);
    return;

ret:
    evbuffer_free(body);
    return;
}

int main() {

    rc = mngr_check_error( "Can't open database", sqlite3_open(database, &db));
    // Ask user whether to create a new database;
    if(rc){
        printf("create a new database? (Y/n) > ");
        char choice = getchar();
        switch (choice) {
            case '\n':
            case 'y':
            case 'Y': 
                rc = mngr_check_error("Create database failed", mngr_create_database(database, &db));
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

    struct event_base *base = event_base_new();
    if (!base) return 1;

    struct evhttp *http = evhttp_new(base);
    if (!http) {
        goto http_fail;
    }

    evhttp_set_gencb(http, root_cb, NULL);
    evhttp_set_cb(http, "/api/classes", mngr_get_classes, NULL);
    rc = evhttp_bind_socket(http, "127.0.0.1", 8080);
    if (rc == 0) rc = event_base_dispatch(base);

    evhttp_free(http);
    event_base_free(base);



//     int OK = 1;
//     // Menu
//     do {
//         printf("MENU:\n0: create new class\n1: List all of the classes\n-1: exit\n");
//         printf("what do you want to do? > ");
//         int choice = -1;
//         scanf("%d", &choice);
// 
//         switch (choice) {
//             case 0: 
//                 char class_name[64];
//                 printf("Please enter the name of class you'd like to add. (Enter to send)\n> "); 
//                 scanf("%s", class_name);
//                 rc = mngr_check_error("Create class failed",
//                         mngr_create_new_class(db, mngr_print, class_name));
//                 if (!rc) printf("Create success\n");
//                     break;
//             case 1:
//                 mngr_check_error("Print classes failed", mngr_print_classes(""));
//                 break;
//             case -1:
//                 OK = 0;
//                 break;
// 
//             default:
//                 printf("reply numbers in 0, 1\n");
//                 break;
//         }
//     } while (OK);

    printf("leaving...");
    return 0;

http_fail:
    event_base_free(base);
    return 1;

fail:
    sqlite3_close(db);
    return(1);
}
