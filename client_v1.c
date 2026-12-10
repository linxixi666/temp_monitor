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
	unsigned int interval_seconds = 10;
	int opt;
	int log_level = LOG_INFO;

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
	log_info("[配置] 服务器=%s:%s，每轮等待=%u秒",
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

		len = packet_build_json(device_id, sample_time, temperature,
				report, sizeof(report));

		if(len < 0)
		{
			fprintf(stderr,"生成温度上报行失败\n");
			return -10;
		}
		log_debug("[打包] 本次温度上报行长度为 %d 字节", len);
		printf("[C3] %s",report);
		sqlite3 *db = pending_db_open("pending.db");
		if (db == NULL)
		{
			return -1;
		}

		rc = tcp_send_report_confirmed(servip, portstr, report, (size_t)len);
		if (rc < 0)
		{
			rc = pending_db_add(db, report);
			if (rc != 0)
			{
				log_error("[缓存] 保存失败，采样时间 %s", sample_time);
				sqlite3_close(db);
				return -1;
			}

			log_warn("[缓存] 未收到入库确认，采样时间 %s 的记录已暂存",
					sample_time);
		}
		else
		{
			sqlite3_int64 pending_id;
			char pending_report[sizeof(report)];

			log_info("[上报] 本轮样本已确认，采样时间 %s", sample_time);

			rc = pending_db_peek(db, &pending_id, pending_report,
					sizeof(pending_report));
			if (rc < 0)
			{
				log_error("[补发] 读取缓存失败");
			}
			else if (rc == 1)
			{
				rc = tcp_send_report_confirmed(servip, portstr, pending_report,
						strlen(pending_report));
				if (rc < 0)
				{
					log_warn("[补发] id=%lld 未收到确认，保留记录",
							(long long)pending_id);
				}
				else if (pending_db_remove(db, pending_id) != 0)
				{
					log_error("[补发] id=%lld 已确认，本地删除失败",
							(long long)pending_id);
				}
				else
				{
					log_info("[补发] id=%lld 已确认，已清理本地记录",
							(long long)pending_id);
				}
			}
		}

		sqlite3_close(db);
		sleep(interval_seconds);

	}


	return 0;
}

