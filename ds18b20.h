/********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  ds18b20.h
 *    Description:  This file 
 *
 *        Version:  1.0.0(07/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "07/12/26 15:21:15"
 *                 
 ********************************************************************************/
#ifndef DS18B20_H
#define DS18B20_H

#include <stddef.h>

int ds18b20_find_path(const char *dev_dir, char *path, size_t path_size);
int ds18b20_read_temperature(const char *path, double *temperature);

#endif

