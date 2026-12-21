/*********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  database.c
 *    Description:  This file 
 *                 
 *        Version:  1.0.0(10/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "10/12/26 11:06:48"
 *                 
 ********************************************************************************/
#include "database.h"

#include <stdio.h>
#include <string.h>
#include <limits.h>

sqlite3 *pending_db_open(const char *path)
{
	sqlite3 *db = NULL;
	const char *sql =
		"CREATE TABLE IF NOT EXISTS pending_reports ("
		"id INTEGER PRIMARY KEY, "
		"report BLOB NOT NULL"
		");";

	int rc = sqlite3_open(path, &db);

	if (rc != SQLITE_OK)
	{
		fprintf(stderr, "打开缓存库 %s 失败：%s\n",
				path, sqlite3_errstr(rc));

		sqlite3_close(db);
		return NULL;
	}

	rc = sqlite3_exec(db, sql, NULL, NULL, NULL);

	if (rc != SQLITE_OK)
	{
		fprintf(stderr, "创建待上报表失败：%s\n", 
				sqlite3_errmsg(db));

		sqlite3_close(db);
		return NULL;
	}

	return db;
}

int pending_db_add(sqlite3 *db,
		const unsigned char *packet,
		size_t packet_len)
{
	const char *sql =
		"INSERT INTO pending_reports (report) VALUES (?);";

	sqlite3_stmt *stmt = NULL;
	int rc;

	if (db == NULL || packet == NULL ||
			packet_len == 0 || packet_len > INT_MAX)
	{
		return -1;
	}

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

	if (rc == SQLITE_OK)
	{
		rc = sqlite3_bind_blob(stmt, 1, packet,
				(int)packet_len, SQLITE_TRANSIENT);
	}

	if (rc == SQLITE_OK)
	{
		rc = sqlite3_step(stmt);
	}

	if (rc != SQLITE_DONE)
	{
		fprintf(stderr, "暂存TLV报文失败：%s\n",
				sqlite3_errmsg(db));

		sqlite3_finalize(stmt);
		return -1;
	}

	sqlite3_finalize(stmt);

	return 0;
}


int pending_db_peek(sqlite3 *db,sqlite3_int64 *id,
					unsigned char *packet,
					size_t packet_size,
					size_t *packet_len)
{
	const char *sql =
		"SELECT id, report FROM pending_reports "
		"ORDER BY id LIMIT 1";

	sqlite3_stmt *stmt = NULL;
	const void *blob;
	int bytes;
	int rc;
	int result = -1;

	if (db == NULL || id == NULL || packet == NULL ||
			packet_size == 0 || packet_len == NULL)
	{
		return -1;
	}

	*packet_len = 0;

	rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);

	if (rc != SQLITE_OK)
	{
		fprintf(stderr, "准备查询语句失败：%s\n",
				sqlite3_errmsg(db));
		return -1;
	}

	rc = sqlite3_step(stmt);

	if (rc == SQLITE_DONE)
	{
		result = 0;
	}
	else if (rc == SQLITE_ROW)
	{
		if (sqlite3_column_type(stmt, 1) == SQLITE_BLOB)
		{
			blob = sqlite3_column_blob(stmt, 1);
			bytes = sqlite3_column_bytes(stmt, 1);

			if (blob != NULL && bytes > 0 &&
					(size_t)bytes <= packet_size)
			{
				memcpy(packet, blob, (size_t)bytes);

				*id = sqlite3_column_int64(stmt, 0);
				*packet_len = (size_t)bytes;

				result = 1;
			}
		}
	}
	else
	{
		fprintf(stderr, "读取缓存记录失败：%s\n",
				sqlite3_errmsg(db));
	}

	sqlite3_finalize(stmt);

	return result;
}



int pending_db_remove(sqlite3 *db, sqlite3_int64 id)
{
	const char *sql = "DELETE FROM pending_reports WHERE id = ?";
	sqlite3_stmt *stmt = NULL;
	int result = -1;

	if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK)
	{
		return -1;
	}

	if (sqlite3_bind_int64(stmt, 1, id) == SQLITE_OK &&
			sqlite3_step(stmt) == SQLITE_DONE &&
			sqlite3_changes(db) == 1)
	{
		result = 0;
	}

	sqlite3_finalize(stmt);
	return result;
}



