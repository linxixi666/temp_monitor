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
#include <string.h>
#include <stdint.h>
#include <arpa/inet.h>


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


static size_t write_tlv_field(unsigned char *dst, size_t capacity,
		unsigned char tag, const void *value,
		size_t value_len)
{
	if (value_len > 255 || capacity < 2 + value_len)
	{
		return 0;
	}

	dst[0] = tag;
	dst[1] = (unsigned char)value_len;
	memcpy(dst + 2, value, value_len);

	return 2 + value_len;
}

int packet_build_tlv(const char *device_id, const char *sample_time,
		double temperature, unsigned char *packet,
		size_t packet_size)
{
	size_t id_len;
	size_t time_len;
	size_t body_len;
	size_t pos = 2;
	long hundredths;
	uint16_t wire_temp;

	if (device_id == NULL || sample_time == NULL || packet == NULL)
	{
		return -1;
	}

	id_len = strlen(device_id);
	time_len = strlen(sample_time);
	if (id_len == 0 || id_len > 255 || time_len != 19)
	{
		return -1;
	}

	if (!(temperature >= -327.68 && temperature <= 327.67))
	{
		return -1;
	}

	
	hundredths = (long)(temperature * 100.0
			+ (temperature >= 0.0 ? 0.5 : -0.5));
	wire_temp = htons((uint16_t)hundredths);

	body_len = (2 + id_len) + (2 + time_len) + (2 + sizeof(wire_temp));
	if (body_len > 255 || packet_size < 2 + body_len)
	{
		return -1;
	}

	packet[0] = 0x10;
	packet[1] = (unsigned char)body_len;

	pos += write_tlv_field(packet + pos, packet_size - pos,
			0x01, device_id, id_len);
	pos += write_tlv_field(packet + pos, packet_size - pos,
			0x02, sample_time, time_len);
	pos += write_tlv_field(packet + pos, packet_size - pos,
			0x03, &wire_temp, sizeof(wire_temp));

	return (int)pos;
}



