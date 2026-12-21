/********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  database.h
 *    Description:  This file 
 *
 *        Version:  1.0.0(10/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "10/12/26 11:05:53"
 *                 
 ********************************************************************************/
#ifndef TEMP_MONITOR_DATABASE_H
#define TEMP_MONITOR_DATABASE_H

#include <sqlite3.h>
#include <stddef.h>

sqlite3 *pending_db_open(const char *path);
int pending_db_add(sqlite3 *db, const unsigned char *packet,
		 			size_t packet_len);
int pending_db_peek(sqlite3 *db, sqlite3_int64 *id, 
		            unsigned char *packet, size_t packet_size,
					size_t *packet_len);
int pending_db_remove(sqlite3 *db, sqlite3_int64 id);

#endif

