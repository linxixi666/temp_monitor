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
	DIR *dirp;
	struct dirent *entry;
	char path[512];
	int fd;
	ssize_t rv;
	char buf[128];
	const char device_id[] = "RPi001";
	char sample_time[20];
	char report[128];
	time_t now;
	struct tm *local_tm;
	int len;
	const char *servip = "studio.weike-iot.com";
	const char *portstr = "2789";
	struct addrinfo hints;
	struct addrinfo *res = NULL;
	struct sockaddr_in *addr;
	int rc;
	struct addrinfo *rp;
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

	while(1)
	{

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

		memset(&hints,0,sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;

		rc = getaddrinfo(servip,portstr,&hints,&res);

		if(rc != 0)
		{
			fprintf(stderr,"解析 %s 失败：%s\n",servip,gai_strerror(rc));
			return -11;
		}

		addr = (struct sockaddr_in *)res->ai_addr;
		printf("[C3] %s 解析得到 %s:%u\n",
				servip,inet_ntoa(addr->sin_addr),(unsigned)ntohs(addr->sin_port));

		for(rp = res;rp != NULL;rp = rp->ai_next)
		{
			sockfd = socket(rp->ai_family,rp->ai_socktype,rp->ai_protocol);
			if(sockfd < 0)
			{
				perror("socket");
				continue;
			}

			if(connect(sockfd,rp->ai_addr,rp->ai_addrlen) == 0)
			{
				break;
			}
			perror("connect");
			close(sockfd);
			sockfd = -1;

		}

		freeaddrinfo(res);

		if(sockfd < 0)
		{
			fprintf(stderr,"未能连接到 %s:%s\n",servip,portstr);
			return -12;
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
