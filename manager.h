#ifndef STUDENT_MANAGER_H
#define STUDENT_MANAGER_H

#include <event2/http.h>
#include <sqlite3.h>

int manager_bootstrap(sqlite3 *db);
void manager_api(sqlite3 *db, struct evhttp_request *req, const char *path);
void manager_error(struct evhttp_request *req, int status, const char *message);

#endif
