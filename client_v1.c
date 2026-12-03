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
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>

#define W1_DEFAULT_DIR "/sys/bus/w1/devices"

int main(void)
{
	DIR *dirp;
	struct dirent *entry;
	char path[512];
	int fd;
	ssize_t rv;
	char buf[128];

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
	snprintf(path,sizeof(path),"%s/%s/w1_slave",W1_DEFAULT_DIR,entry->d_name);
	printf("[C2] 温度文件路径：%s\n",path);
	closedir(dirp);
	fd = open(path,O_RDONLY);
	if(fd < 0)
	{
		perror("open w1_slave");
		return -3;
	}

	memset(buf,0,sizeof(buf));
	rv = read(fd,buf,sizeof(buf) - 1);
	if(rv < 0)
	{
		perror("read w1_slave");
		close(fd);
		return -4;
	}

	close(fd);
	printf("[C2] 从温度文件读到 %zd 字节\n%s",rv,buf);

	if(strstr(buf,"YES\n") == NULL)
	{
		fprintf(stderr,"本次采样未通过 CRC 校验\n");
			close(fd);
		return -5;
	}

    char *temp_text = strstr(buf,"t=");
	if(temp_text == NULL)
	{
		fprintf(stderr,"温度文件未找到 t=\n");
		return -6;
	}
	double temperature = atof(temp_text + 2)/1000.0;
	printf("[C2 ] 温度为 %.3f 摄氏度\n",temperature);

	return 0;
}

