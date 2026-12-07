/*********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  ds18b20.c
 *    Description:  This file 
 *                 
 *        Version:  1.0.0(07/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "07/12/26 15:30:34"
 *                 
 ********************************************************************************/
#include "ds18b20.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

int ds18b20_find_path(const char *dev_dir, char *path, size_t path_size)
{
	DIR *dirp;
	struct dirent *entry;
	int len;

	dirp = opendir(dev_dir);
	if (dirp == NULL)
	{
		perror("opendir");
		return -1;
	}

	errno = 0;
	while ((entry = readdir(dirp)) != NULL)
	{
		if (strncmp(entry->d_name, "28-", 3) == 0)
		{
			break;
		}
	}

	if (entry == NULL)
	{
		if (errno != 0)
		{
			perror("readdir");
		}
		else
		{
			fprintf(stderr, "目录中没有找到 DS18B20\n");
		}

		closedir(dirp);
		return -2;
	}

	printf("[C1] 找到传感器：%s\n", entry->d_name);

	len = snprintf(path, path_size, "%s/%s/w1_slave",
			dev_dir, entry->d_name);
	closedir(dirp);

	if (len < 0 || (size_t)len >= path_size)
	{
		fprintf(stderr, "生成温度文件路径失败或路径过长\n");
		return -3;
	}

	return 0;
}


