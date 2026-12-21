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
#include "packet.h"
#include "third_party/rxi-log/log.h"
#include "database.h"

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

static void resend_one_pending(sqlite3 *db,const char *host,
		const char *port)
{
	sqlite3_int64 pending_id;
	unsigned char pending_packet[257];
	size_t pending_len = 0;
	int rc;

	rc = pending_db_peek(db, &pending_id,
			pending_packet,
			sizeof(pending_packet),
			&pending_len);

	if (rc == 0)
	{
		log_debug("[补发] 当前没有缓存记录");
		return;
	}

	if (rc < 0)
	{
		log_error("[补发] 读取缓存失败");
		return;
	}

	rc = tcp_send_report_confirmed(host, port,
			pending_packet,
			pending_len);

	if (rc != 0)
	{
		log_warn("[补发] id=%lld 未收到确认，保留缓存",
				(long long)pending_id);
		return;
	}

	rc = pending_db_remove(db, pending_id);

	if (rc != 0)
	{
		log_error("[补发] id=%lld 已确认，但删除失败",
				(long long)pending_id);
		return;
	}

	log_info("[补发] id=%lld，%zu字节，补发成功并删除缓存",
			(long long)pending_id, pending_len);
}

static int wait_next_sample(struct timespec *next,
							unsigned int interval_seconds)
{
	struct timespec current;
	int rc;

	if (clock_gettime(CLOCK_MONOTONIC, &current) < 0)
	{
		perror("clock_gettime");
		return -1;
	}
	do
	{
		next->tv_sec += interval_seconds;
	}while (next->tv_sec < current.tv_sec ||
			(next->tv_sec == current.tv_sec &&
			 next->tv_nsec < current.tv_nsec));

	do
	{
		rc = clock_nanosleep(CLOCK_MONOTONIC, 
							TIMER_ABSTIME, 
							next, NULL);
	}while (rc == EINTR);

	if (rc != 0)
	{
		log_error("定时等待失败：%s", strerror(rc));
	}

	return 0;
}


int main(int argc,char *argv[])
{
	char path[512];
	const char device_id[] = "RPi001";
	char sample_time[20];
	unsigned char packet[257];
	time_t now;
	struct tm *local_tm;
	int len;
	const char *servip = "studio.weike-iot.com";
	const char *portstr = "2789";
	int rc;
	unsigned int interval_seconds = 10;
	int opt;
	int log_level = LOG_INFO;
	struct timespec next_sample;

	while ((opt = getopt(argc, argv, "t:i:p:d")) != -1)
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

			case 'd':
				log_level = LOG_DEBUG;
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

	log_set_level(log_level);
	log_info("[配置] 服务器=%s:%s，目标采样周期=%u秒",
			servip, portstr, interval_seconds);

	rc = ds18b20_find_path(W1_DEFAULT_DIR, path, sizeof(path));
	if (rc != 0)
	{
		return rc;
	}
	
	printf("[C2] 温度文件路径：%s\n", path);
	
	if (clock_gettime(CLOCK_MONOTONIC, &next_sample) < 0)
	{
		perror("clock_gettime");
		return -1;
	}

	while (1)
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

		len = packet_build_tlv(device_id, sample_time, temperature,
				packet, sizeof(packet));

		if (len < 0)
		{
			log_error("[TLV] 温度报文打包失败");
			return -10;
		}

		log_debug("[TLV] 报文长度为 %d 字节", len);

		if (log_level == LOG_DEBUG)
		{
			printf("[TLV] 报文内容：");

			for (int i = 0; i < len; i++)
			{
				printf("%02X ", (unsigned int)packet[i]);
			}

			printf("\n");
		}

		sqlite3 *db = pending_db_open("pending_tlv.db");

		if (db == NULL)
		{
			log_error("[DB] 打开缓存数据库失败");
			return -1;
		}

		rc = tcp_send_report_confirmed(servip, portstr,
				packet, (size_t)len);

		if (rc == 0)
		{
			log_info("[上报] TLV报文已确认，采样时间 %s",
					sample_time);

			resend_one_pending(db, servip, portstr);
		}
		else
		{
			rc = pending_db_add(db, packet, (size_t)len);

			if (rc != 0)
			{
				log_error("[缓存] 保存TLV报文失败");
				sqlite3_close(db);
				return -1;
			}

			log_warn("[缓存] 网络上报未确认，已暂存 %d 字节",
					len);
		}

		sqlite3_close(db);

		if (wait_next_sample(&next_sample, interval_seconds) != 0)
		{
			return -1;
		}
	}


return 0;
}

