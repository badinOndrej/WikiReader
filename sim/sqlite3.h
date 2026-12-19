#ifndef SIM_SQLITE3_H
#define SIM_SQLITE3_H

#include <stdint.h>

#define SQLITE_OK   0
#define SQLITE_ROW  100
#define SQLITE_DONE 101

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef long long sqlite3_int64;
typedef void (*sqlite3_destructor_type)(void *);

#define SQLITE_STATIC    ((sqlite3_destructor_type)0)
#define SQLITE_TRANSIENT ((sqlite3_destructor_type)-1)

#ifdef __cplusplus
extern "C" {
#endif

int sqlite3_open(const char *filename, sqlite3 **ppDb);
int sqlite3_close(sqlite3 *db);
const char *sqlite3_errmsg(sqlite3 *db);
int sqlite3_exec(sqlite3 *db, const char *sql, int (*cb)(void *, int, char **, char **), void *arg, char **errmsg);
void sqlite3_free(void *p);
int sqlite3_prepare_v2(sqlite3 *db, const char *zSql, int nByte, sqlite3_stmt **ppStmt, const char **pzTail);
int sqlite3_step(sqlite3_stmt *stmt);
int sqlite3_finalize(sqlite3_stmt *stmt);
int sqlite3_column_int(sqlite3_stmt *stmt, int iCol);
sqlite3_int64 sqlite3_column_int64(sqlite3_stmt *stmt, int iCol);
const unsigned char *sqlite3_column_text(sqlite3_stmt *stmt, int iCol);
const void *sqlite3_column_blob(sqlite3_stmt *stmt, int iCol);
int sqlite3_column_bytes(sqlite3_stmt *stmt, int iCol);
int sqlite3_bind_text(sqlite3_stmt *stmt, int idx, const char *val, int n, sqlite3_destructor_type d);
int sqlite3_bind_blob(sqlite3_stmt *stmt, int idx, const void *val, int n, sqlite3_destructor_type d);
int sqlite3_bind_int(sqlite3_stmt *stmt, int idx, int val);
int sqlite3_bind_int64(sqlite3_stmt *stmt, int idx, sqlite3_int64 val);
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3 *db);

#ifdef __cplusplus
}
#endif

#endif // SIM_SQLITE3_H
