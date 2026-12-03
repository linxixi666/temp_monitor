/* *********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  client_v1.c
 *    Description:  This file 
 *                 
 *        Version:  1.0.0(03/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "03/12/26 16:41:04"
 *                 
 *********************************************************************************
 */

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#define W1_DEFAULT_DIR "/sys/bus/w1/devices"

int main(void)
{
	DIR *dirp;
	struct dirent *entry;

	dirp = opendir(W1_DEFAULT_DIR);
	if(dirp == NULL)
	{
		perror("opendir");
		return -1;
	}

	errno = 0;
	while((entry = readdir(dirp)) != NULL)
	{
		if(strncmp(entry->d_name,"28-",3) == 0)
		{
			break;
		}
	}

	if(entry == NULL)
	{
		if(errno != 0)
		{
			perror("readdir");
		}
		else
		{
			fprintf(stderr,"目录中没有找到DS18B20\n");
		}

		closedir(dirp);
		return -2;
	}
	printf("[C1] 找到传感器：%s\n",entry->d_name);
	closedir(dirp);
	return 0;
}

