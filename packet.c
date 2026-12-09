/*********************************************************************************
 *      Copyright:  (C) 2026 LingYun IoT System Studio
 *                  All rights reserved.
 *
 *       Filename:  packet.c
 *    Description:  This file 
 *                 
 *        Version:  1.0.0(09/12/26)
 *         Author:  Guo Wenxue <guowenxue@gmail.com>
 *      ChangeLog:  1, Release initial version on "09/12/26 13:12:58"
 *                 
 ********************************************************************************/
#include "packet.h"

#include <math.h>
#include <stdio.h>

int packet_build_json(const char *device_id, const char *sample_time,
		double temperature, char *report, size_t report_size)
{
	int len;

	if (device_id == NULL || sample_time == NULL ||
			report == NULL || report_size == 0 || !isfinite(temperature))
	{
		return -1;
	}

	len = snprintf(report, report_size,
			"{\"device_id\":\"%s\","
			"\"sample_time\":\"%s\","
			"\"temperature\":%.2f}\n",
			device_id, sample_time, temperature);

	if (len < 0 || (size_t)len >= report_size)
	{
		return -1;
	}

	return len;
}


