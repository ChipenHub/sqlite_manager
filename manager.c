#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <event2/buffer.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include "manager.h"

#define SALT_LEN 16
#define HASH_LEN 32
#define TOKEN_LEN 32
#define SESSION_AGE "28800"
#define MAX_FIELDS 3
#define MAX_ID 9007199254740991LL

static void json_reply(struct evhttp_request *req, int status, const char *json) {
    struct evbuffer *body = evbuffer_new();
    if (!body || evbuffer_add(body, json, strlen(json)) < 0) {
        if (body) evbuffer_free(body);
        evhttp_send_error(req, 500, NULL);
        return;
    }
    struct evkeyvalq *headers = evhttp_request_get_output_headers(req);
    evhttp_add_header(headers, "Content-Type", "application/json; charset=utf-8");
    evhttp_add_header(headers, "Cache-Control", "no-store");
    evhttp_send_reply(req, status, NULL, body);
    evbuffer_free(body);
}

void manager_error(struct evhttp_request *req, int status, const char *message) {
    // All messages are fixed strings without characters needing JSON escaping.
    char json[256];
    snprintf(json, sizeof(json), "{\"error\":\"%s\"}", message);
    json_reply(req, status, json);
}

static void db_error(sqlite3 *db, struct evhttp_request *req) {
    if (sqlite3_errcode(db) == SQLITE_CONSTRAINT) {
        manager_error(req, 409, "Duplicate record, missing reference, or record still in use");
    } else {
        fprintf(stderr, "Database operation failed: %s\n", sqlite3_errmsg(db));
        manager_error(req, 500, "Database operation failed");
    }
}

static int password_hash(const char *password, const unsigned char *salt, unsigned char *hash) {
    return PKCS5_PBKDF2_HMAC(password, (int)strlen(password), salt, SALT_LEN,
        600000, EVP_sha256(), HASH_LEN, hash);
}

static int bind_password(sqlite3_stmt *stmt, const char *password) {
    unsigned char salt[SALT_LEN], hash[HASH_LEN];
    if (RAND_bytes(salt, SALT_LEN) != 1 || !password_hash(password, salt, hash)) return 0;
    int ok = sqlite3_bind_blob(stmt, sqlite3_bind_parameter_index(stmt, ":salt"),
            salt, SALT_LEN, SQLITE_TRANSIENT) == SQLITE_OK &&
        sqlite3_bind_blob(stmt, sqlite3_bind_parameter_index(stmt, ":hash"),
            hash, HASH_LEN, SQLITE_TRANSIENT) == SQLITE_OK;
    OPENSSL_cleanse(hash, sizeof(hash));
    return ok;
}

static int valid_text(const char *text, int length, int min, int max) {
    return text && length >= min && length <= max && (int)strlen(text) == length &&
        text[strspn(text, " \t\r\n")] != '\0';
}

int manager_bootstrap(sqlite3 *db) {
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db, "SELECT 1 FROM admins LIMIT 1", -1, &stmt, NULL);
    if (rc == SQLITE_OK) rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_ROW) return 1;
    if (rc != SQLITE_DONE) goto fail;

    const char *username = getenv("STUDENT_ADMIN_USER");
    const char *password = getenv("STUDENT_ADMIN_PASSWORD");
    if (!username) username = "admin";
    if (!valid_text(username, (int)strlen(username), 1, 64) || !password ||
        !valid_text(password, (int)strlen(password), 1, 128)) {
        fprintf(stderr, "Set STUDENT_ADMIN_PASSWORD (12–128 bytes) before first launch. The default username is admin.\n");
        return 0;
    }
    stmt = NULL;
    int ok = sqlite3_prepare_v2(db,
        "INSERT INTO admins(username,role,salt,password_hash)"
        " SELECT ?, 'owner', :salt, :hash WHERE NOT EXISTS (SELECT 1 FROM admins)",
        -1, &stmt, NULL) == SQLITE_OK &&
        sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC) == SQLITE_OK &&
        bind_password(stmt, password) && sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    if (ok) return 1;
fail:
    fprintf(stderr, "Could not initialize the first administrator: %s\n", sqlite3_errmsg(db));
    return 0;
}

enum field_type { TEXT, ID, SCORE, ROLE, PASSWORD };
struct field { const char *name; enum field_type type; int max; };
struct resource {
    const char *name;
    struct field fields[MAX_FIELDS];
    const char *list, *insert, *update, *remove;
};

#define LIST(select) "SELECT json_group_array(json(item)) FROM (" select ")"
static const struct resource resources[] = {
    {"classes", {{"name", TEXT, 100}},
        LIST("SELECT json_object('id',id,'name',name) item FROM classes ORDER BY name, id"),
        "INSERT INTO classes(name) VALUES(:name)",
        "UPDATE classes SET name=:name WHERE id=:id",
        "DELETE FROM classes WHERE id=:id"},
    {"students", {{"student_no", TEXT, 64}, {"name", TEXT, 100}, {"class_id", ID, 0}},
        LIST("SELECT json_object('id',s.id,'student_no',s.student_no,'name',s.name,"
             "'class_id',s.class_id,'class_name',c.name) item FROM students s"
             " JOIN classes c ON c.id=s.class_id ORDER BY s.student_no, s.id"),
        "INSERT INTO students(student_no,name,class_id) VALUES(:student_no,:name,:class_id)",
        "UPDATE students SET student_no=:student_no,name=:name,class_id=:class_id WHERE id=:id",
        "DELETE FROM students WHERE id=:id"},
    {"courses", {{"code", TEXT, 64}, {"name", TEXT, 100}},
        LIST("SELECT json_object('id',id,'code',code,'name',name) item FROM courses ORDER BY code, id"),
        "INSERT INTO courses(code,name) VALUES(:code,:name)",
        "UPDATE courses SET code=:code,name=:name WHERE id=:id",
        "DELETE FROM courses WHERE id=:id"},
    {"grades", {{"student_id", ID, 0}, {"course_id", ID, 0}, {"score", SCORE, 0}},
        LIST("SELECT json_object('id',g.id,'student_id',g.student_id,'course_id',g.course_id,"
             "'score',g.score,'student_no',s.student_no,'student_name',s.name,"
             "'course_code',c.code,'course_name',c.name) item FROM grades g"
             " JOIN students s ON s.id=g.student_id JOIN courses c ON c.id=g.course_id"
             " ORDER BY s.student_no, c.code, g.id"),
        "INSERT INTO grades(student_id,course_id,score) VALUES(:student_id,:course_id,:score)",
        "UPDATE grades SET student_id=:student_id,course_id=:course_id,score=:score WHERE id=:id",
        "DELETE FROM grades WHERE id=:id"},
    {"admins", {{"username", TEXT, 64}, {"role", ROLE, 0}, {"password", PASSWORD, 128}},
        LIST("SELECT json_object('id',id,'username',username,'role',role) item FROM admins ORDER BY username, id"),
        "INSERT INTO admins(username,role,salt,password_hash) VALUES(:username,:role,:salt,:hash)",
        "UPDATE admins SET username=:username,role=:role,salt=coalesce(:salt,salt),"
        " password_hash=coalesce(:hash,password_hash) WHERE id=:id",
        "DELETE FROM admins WHERE id=:id"},
};
#undef LIST

static int valid_field(const struct field *field, sqlite3_value *value, int login) {
    int type = sqlite3_value_type(value);
    if (field->type == ID)
        return type == SQLITE_INTEGER && sqlite3_value_int64(value) > 0 && sqlite3_value_int64(value) <= MAX_ID;
    if (field->type == SCORE) {
        double n = sqlite3_value_double(value);
        return (type == SQLITE_INTEGER || type == SQLITE_FLOAT) && n >= 0 && n <= 100;
    }
    if (type != SQLITE_TEXT) return 0;
    const char *text = (const char *)sqlite3_value_text(value);
    if (field->type == ROLE)
        return valid_text(text, sqlite3_value_bytes(value), 1, 6) &&
            (!strcmp(text, "owner") || !strcmp(text, "editor") || !strcmp(text, "viewer"));
    return valid_text(text, sqlite3_value_bytes(value), field->type == PASSWORD && !login ? 12 : 1, field->max);
}

static void free_fields(sqlite3_value **values) {
    for (int i = 0; i < MAX_FIELDS; i++) sqlite3_value_free(values[i]);
}

static int read_fields(sqlite3 *db, struct evhttp_request *req, const struct field *fields,
        sqlite3_value **values, int optional_password, int login) {
    struct evbuffer *body = evhttp_request_get_input_buffer(req);
    size_t length = evbuffer_get_length(body);
    const unsigned char *json = evbuffer_pullup(body, -1);
    sqlite3_stmt *stmt = NULL;
    if (!length || !json || memchr(json, '\0', length)) goto invalid;
    // Pass NULL to json_each for invalid JSON or a non-object root.
    if (sqlite3_prepare_v2(db,
            "WITH input AS (SELECT CASE WHEN json_valid(?1) THEN"
            " CASE WHEN json_type(?1)='object' THEN ?1 END END obj)"
            " SELECT key, type, atom FROM input, json_each(obj) WHERE obj IS NOT NULL",
            -1, &stmt, NULL) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 1, (const char *)json, (int)length, SQLITE_STATIC) != SQLITE_OK) goto failed;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const char *key = (const char *)sqlite3_column_text(stmt, 0);
        if (!key || (int)strlen(key) != sqlite3_column_bytes(stmt, 0)) goto invalid;
        int i = 0;
        while (i < MAX_FIELDS && fields[i].name && strcmp(key, fields[i].name)) i++;
        if (i == MAX_FIELDS || !fields[i].name || values[i]) goto invalid;
        const char *type = (const char *)sqlite3_column_text(stmt, 1);
        if (!type || !strcmp(type, "true") || !strcmp(type, "false") ||
            !valid_field(&fields[i], sqlite3_column_value(stmt, 2), login)) goto invalid;
        values[i] = sqlite3_value_dup(sqlite3_column_value(stmt, 2));
        if (!values[i]) goto failed;
    }
    if (rc != SQLITE_DONE) goto failed;
    for (int i = 0; i < MAX_FIELDS && fields[i].name; i++)
        if (!values[i] && !(optional_password && fields[i].type == PASSWORD)) goto invalid;
    sqlite3_finalize(stmt);
    return 1;
invalid:
    sqlite3_finalize(stmt);
    manager_error(req, 400, "Missing or invalid request fields");
    return 0;
failed:
    sqlite3_finalize(stmt);
    manager_error(req, 500, "Could not process request data");
    return 0;
}

struct identity { sqlite3_int64 id; char role[7]; };

static int cookie_digest(struct evhttp_request *req, unsigned char *digest) {
    const char *cookie = evhttp_find_header(evhttp_request_get_input_headers(req), "Cookie");
    while (cookie && *cookie) {
        cookie += strspn(cookie, " \t");
        size_t length = strcspn(cookie, ";");
        if (length == 4 + TOKEN_LEN * 2 && !strncmp(cookie, "sid=", 4) &&
            strspn(cookie + 4, "0123456789abcdef") == TOKEN_LEN * 2)
            return SHA256((const unsigned char *)cookie + 4, TOKEN_LEN * 2, digest) != NULL;
        cookie = cookie[length] == ';' ? cookie + length + 1 : NULL;
    }
    return 0;
}

static int identify(sqlite3 *db, struct evhttp_request *req, struct identity *user) {
    unsigned char digest[HASH_LEN];
    if (!cookie_digest(req, digest)) return SQLITE_DONE;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db,
        "SELECT a.id,a.role FROM sessions s JOIN admins a ON a.id=s.admin_id"
        " WHERE s.token_hash=? AND s.expires_at>unixepoch()", -1, &stmt, NULL);
    if (rc == SQLITE_OK) rc = sqlite3_bind_blob(stmt, 1, digest, HASH_LEN, SQLITE_STATIC);
    if (rc == SQLITE_OK) rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        user->id = sqlite3_column_int64(stmt, 0);
        snprintf(user->role, sizeof(user->role), "%s", sqlite3_column_text(stmt, 1));
    }
    sqlite3_finalize(stmt);
    return rc;
}

static int start_session(sqlite3 *db, struct evhttp_request *req, sqlite3_int64 id) {
    unsigned char token[TOKEN_LEN], digest[HASH_LEN];
    char hex[TOKEN_LEN * 2 + 1];
    if (RAND_bytes(token, TOKEN_LEN) != 1) return 0;
    for (int i = 0; i < TOKEN_LEN; i++) snprintf(hex + 2*i, 3, "%02x", (unsigned)token[i]);
    if (!SHA256((const unsigned char *)hex, TOKEN_LEN * 2, digest)) return 0;
    sqlite3_stmt *stmt = NULL;
    int ok = sqlite3_exec(db, "DELETE FROM sessions WHERE expires_at<=unixepoch()", NULL, NULL, NULL) == SQLITE_OK &&
        sqlite3_prepare_v2(db, "INSERT INTO sessions VALUES(?,?,unixepoch()+" SESSION_AGE ")", -1, &stmt, NULL) == SQLITE_OK &&
        sqlite3_bind_blob(stmt, 1, digest, HASH_LEN, SQLITE_STATIC) == SQLITE_OK &&
        sqlite3_bind_int64(stmt, 2, id) == SQLITE_OK && sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    if (!ok) return 0;
    char cookie[160];
    snprintf(cookie, sizeof(cookie), "sid=%s; HttpOnly; SameSite=Strict; Path=/; Max-Age=" SESSION_AGE, hex);
    return evhttp_add_header(evhttp_request_get_output_headers(req), "Set-Cookie", cookie) == 0;
}

static void login(sqlite3 *db, struct evhttp_request *req) {
    static const struct field fields[MAX_FIELDS] = {{"username", TEXT, 64}, {"password", PASSWORD, 128}};
    sqlite3_value *values[MAX_FIELDS] = {0};
    sqlite3_stmt *stmt = NULL;
    if (!read_fields(db, req, fields, values, 0, 1)) goto done;
    int rc = sqlite3_prepare_v2(db, "SELECT id,salt,password_hash FROM admins WHERE username=?", -1, &stmt, NULL);
    if (rc == SQLITE_OK) rc = sqlite3_bind_value(stmt, 1, values[0]);
    if (rc == SQLITE_OK) rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) {
        db_error(db, req);
        goto done;
    }
    static const unsigned char dummy_salt[SALT_LEN] = {0};
    unsigned char hash[HASH_LEN];
    int ok = password_hash((const char *)sqlite3_value_text(values[1]),
        rc == SQLITE_ROW ? sqlite3_column_blob(stmt, 1) : dummy_salt, hash);
    int valid = ok && rc == SQLITE_ROW && CRYPTO_memcmp(hash, sqlite3_column_blob(stmt, 2), HASH_LEN) == 0;
    OPENSSL_cleanse(hash, sizeof(hash));
    sqlite3_int64 id = valid ? sqlite3_column_int64(stmt, 0) : 0;
    sqlite3_finalize(stmt);
    stmt = NULL;
    if (!ok || (valid && !start_session(db, req, id))) manager_error(req, 500, "Could not create a session");
    else if (!valid) manager_error(req, 401, "Invalid username or password");
    else json_reply(req, 200, "{\"ok\":true}");
done:
    sqlite3_finalize(stmt);
    free_fields(values);
}

static void logout(sqlite3 *db, struct evhttp_request *req) {
    unsigned char digest[HASH_LEN];
    if (cookie_digest(req, digest)) {
        sqlite3_stmt *stmt = NULL;
        int ok = sqlite3_prepare_v2(db, "DELETE FROM sessions WHERE token_hash=?", -1, &stmt, NULL) == SQLITE_OK &&
            sqlite3_bind_blob(stmt, 1, digest, HASH_LEN, SQLITE_STATIC) == SQLITE_OK && sqlite3_step(stmt) == SQLITE_DONE;
        sqlite3_finalize(stmt);
        if (!ok) {
            db_error(db, req);
            return;
        }
    }
    evhttp_add_header(evhttp_request_get_output_headers(req), "Set-Cookie", "sid=; HttpOnly; SameSite=Strict; Path=/; Max-Age=0");
    json_reply(req, 200, "{\"ok\":true}");
}

static void query(sqlite3 *db, struct evhttp_request *req, const char *sql, sqlite3_int64 id) {
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) == SQLITE_OK &&
        (!id || sqlite3_bind_int64(stmt, 1, id) == SQLITE_OK) && sqlite3_step(stmt) == SQLITE_ROW) {
        const char *json = (const char *)sqlite3_column_text(stmt, 0);
        if (json) json_reply(req, 200, json);
        else db_error(db, req);
    } else db_error(db, req);
    sqlite3_finalize(stmt);
}

static void write_record(sqlite3 *db, struct evhttp_request *req, const struct resource *res,
        enum evhttp_cmd_type method, sqlite3_int64 id, int self) {
    sqlite3_value *values[MAX_FIELDS] = {0};
    sqlite3_stmt *stmt = NULL;
    if (self && method == EVHTTP_REQ_DELETE) {
        manager_error(req, 403, "You cannot delete your own account");
        return;
    }
    if (method != EVHTTP_REQ_DELETE && !read_fields(db, req, res->fields, values, id != 0, 0)) goto done;
    if (self && strcmp((const char *)sqlite3_value_text(values[1]), "owner")) {
        manager_error(req, 403, "You cannot change your own role");
        goto done;
    }
    const char *sql = method == EVHTTP_REQ_DELETE ? res->remove : id ? res->update : res->insert;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK) goto fail;
    if (id && sqlite3_bind_int64(stmt, sqlite3_bind_parameter_index(stmt, ":id"), id) != SQLITE_OK) goto fail;
    for (int i = 0; i < MAX_FIELDS && values[i]; i++) {
        if (res->fields[i].type == PASSWORD) {
            if (!bind_password(stmt, (const char *)sqlite3_value_text(values[i]))) goto fail;
        } else {
            char param[32];
            snprintf(param, sizeof(param), ":%s", res->fields[i].name);
            if (sqlite3_bind_value(stmt, sqlite3_bind_parameter_index(stmt, param), values[i]) != SQLITE_OK) goto fail;
        }
    }
    if (sqlite3_step(stmt) != SQLITE_DONE) goto fail;
    if (!sqlite3_changes(db)) manager_error(req, 404, "Record not found");
    else {
        char json[64];
        if (!id) id = sqlite3_last_insert_rowid(db);
        snprintf(json, sizeof(json), "{\"id\":%lld}", (long long)id);
        json_reply(req, method == EVHTTP_REQ_POST ? 201 : 200, json);
    }
    goto done;
fail:
    db_error(db, req);
done:
    sqlite3_finalize(stmt);
    free_fields(values);
}

void manager_api(sqlite3 *db, struct evhttp_request *req, const char *path) {
    enum evhttp_cmd_type method = evhttp_request_get_command(req);
    if (method == EVHTTP_REQ_POST || method == EVHTTP_REQ_PUT || method == EVHTTP_REQ_DELETE) {
        const char *type = evhttp_find_header(evhttp_request_get_input_headers(req), "Content-Type");
        if (!type || strncmp(type, "application/json", 16) || (type[16] && type[16] != ';')) {
            manager_error(req, 415, "Use application/json for this request");
            return;
        }
    }
    if (!strcmp(path, "login") || !strcmp(path, "logout")) {
        if (method != EVHTTP_REQ_POST) manager_error(req, 405, "Only POST is supported");
        else if (!strcmp(path, "login")) login(db, req);
        else logout(db, req);
        return;
    }
    struct identity user;
    int rc = identify(db, req, &user);
    if (rc != SQLITE_ROW) {
        if (rc == SQLITE_DONE) manager_error(req, 401, "Sign in to continue");
        else db_error(db, req);
        return;
    }
    if (!strcmp(path, "me")) {
        if (method != EVHTTP_REQ_GET) manager_error(req, 405, "Only GET is supported");
        else query(db, req, "SELECT json_object('id',id,'username',username,'role',role) FROM admins WHERE id=?", user.id);
        return;
    }

    const char *slash = strchr(path, '/');
    size_t length = slash ? (size_t)(slash - path) : strlen(path);
    const struct resource *res = NULL;
    for (size_t i = 0; i < sizeof(resources) / sizeof(resources[0]); i++)
        if (strlen(resources[i].name) == length && !strncmp(path, resources[i].name, length)) res = &resources[i];
    sqlite3_int64 id = 0;
    if (slash && slash[1] && slash[1 + strspn(slash + 1, "0123456789")] == '\0') {
        errno = 0;
        id = strtoll(slash + 1, NULL, 10);
        if (errno || id > MAX_ID) id = 0;
    }
    if (!res || (slash && !id)) {
        manager_error(req, 404, "Endpoint not found");
        return;
    }
    int admins = !strcmp(res->name, "admins");
    if ((admins && strcmp(user.role, "owner")) || (method != EVHTTP_REQ_GET && !strcmp(user.role, "viewer"))) {
        manager_error(req, 403, "You do not have permission for this operation");
    } else if (!id && method == EVHTTP_REQ_GET) {
        query(db, req, res->list, 0);
    } else if ((!id && method == EVHTTP_REQ_POST) || (id && (method == EVHTTP_REQ_PUT || method == EVHTTP_REQ_DELETE))) {
        write_record(db, req, res, method, id, admins && id == user.id);
    } else manager_error(req, 405, "Method not supported");
}
