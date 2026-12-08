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
#include "socket.h"
#include "ds18b20.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <limits.h>

#define W1_DEFAULT_DIR "/sys/bus/w1/devices"

static unsigned int parse_positive(const char *text,unsigned int max_value)
{
	char *end;
	unsigned long value;

	errno = 0;
	value = strtoul(text,&end,10);

	if(errno == ERANGE || *end != '\0' || value == 0 || value > max_value)
	{
		return 0;
	}
	return (unsigned int)value;
}

int main(int argc,char *argv[])
{
	char path[512];
	const char device_id[] = "RPi001";
	char sample_time[20];
	char report[128];
	time_t now;
	struct tm *local_tm;
	int len;
	const char *servip = "studio.weike-iot.com";
	const char *portstr = "2789";
	int rc;
	int sockfd = -1;
	unsigned int interval_seconds = 10;
	int opt;


	while ((opt = getopt(argc, argv, "t:i:p:")) != -1)
	{
		switch (opt)
		{
			case 't':
				interval_seconds = parse_positive(optarg, UINT_MAX);
				if (interval_seconds == 0)
				{
					fprintf(stderr, "采样间隔无效：%s，请输入正整数秒数\n", optarg);
					return 1;
				}
				break;

			case 'i':
				if (optarg[0] == '\0')
				{
					fprintf(stderr, "服务器地址不能为空\n");
					return 1;
				}
				servip = optarg;
				break;

			case 'p':
				if (parse_positive(optarg, 65535) == 0)
				{
					fprintf(stderr, "端口无效：%s，请输入 1 到 65535 的整数\n", optarg);
					return 1;
				}
				portstr = optarg;
				break;

			default:
				fprintf(stderr, "用法：%s [-t 秒数] [-i 域名或IP] [-p 端口]\n",
						argv[0]);
				return 1;
		}
	}

	if (optind < argc)
	{
		fprintf(stderr, "多余的参数：%s\n", argv[optind]);
		return 1;
	}

	printf("[配置] 服务器=%s:%s，每轮等待=%u秒\n",
			servip, portstr, interval_seconds);

	rc = ds18b20_find_path(W1_DEFAULT_DIR, path, sizeof(path));
	if (rc != 0)
	{
		return rc;
	}

	printf("[C2] 温度文件路径：%s\n", path);

while(1)
{
	double temperature;

	rc = ds18b20_read_temperature(path,&temperature);
	if(rc !=0)
	{
		return rc;
	}
	printf("[C2] 温度为 %.3f 摄氏度\n",temperature);


	now = time(NULL);

	if(now ==(time_t)-1)
	{
		perror("time");
		return -7;
	}

	local_tm = localtime(&now);
	if(local_tm == NULL)
	{
		perror("localtime");
		return -8;
	}

	if(strftime(sample_time,sizeof(sample_time),
				"%Y-%m-%d %H:%M:%S",local_tm) == 0)
	{
		fprintf(stderr,"采样时间格式失败\n");
		return -9;
	}

	len = snprintf(report,sizeof(report),"%s,%s,%.2f\n",
			device_id,sample_time,temperature);
	if(len < 0 || (size_t)len >= sizeof(report))
	{
		fprintf(stderr,"生成温度上报行失败\n");
		return -10;
	}
	printf("[C3] %s",report);

	sockfd = tcp_connect_server(servip,portstr);
	if(sockfd < 0)
	{
		return sockfd;
	}
	printf("[C3] 已连接 %s:%s\n",servip,portstr);

	size_t total = (size_t)len;
	size_t sent = 0;
	while(sent < total)
	{
		ssize_t n = send(sockfd,report + sent ,total-sent,MSG_NOSIGNAL);

		if(n < 0 && errno == EINTR)
		{
			continue;
		}

		if(n <= 0)
		{
			if(n < 0)
			{
				perror("send");
			}
			else
			{
				fprintf(stderr,"发送温度记录,本次发送了0字节\n");
			}

			close(sockfd);
			return -13;
		}
		sent += (size_t)n;
	}
	printf("[C3]温度上报行已发送，共 %zu 字节\n",sent);
	close(sockfd);
	sleep(interval_seconds);
}
return 0;
}
;
