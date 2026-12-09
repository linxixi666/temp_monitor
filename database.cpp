#include "database.h"

#include <cstdio>
#include <cstring>
#include <unistd.h>

TemperatureDatabase::~TemperatureDatabase()
{
    if (insert_ != nullptr)
    {
        mysql_stmt_close(insert_);
    }
    if (connection_ != nullptr)
    {
        mysql_close(connection_);
    }
}

bool TemperatureDatabase::open(const char *config_file, const char *database_name)
{
    if (!config_file || !*config_file || !database_name || !*database_name)
    {
        std::fprintf(stderr, "[DB] 请设置 TEMP_MONITOR_MYSQL_CNF 和 TEMP_MONITOR_DB\n");
        return false;
    }
    if (access(config_file, R_OK) != 0)
    {
        std::perror("[DB] 读取 MySQL 连接配置");
        return false;
    }
    connection_ = mysql_init(nullptr);
    if (connection_ == nullptr)
    {
        std::fprintf(stderr, "[DB] mysql_init 失败\n");
        return false;
    }
    if (mysql_options(connection_, MYSQL_READ_DEFAULT_FILE, config_file) ||
        mysql_options(connection_, MYSQL_SET_CHARSET_NAME, "utf8mb4") ||
        !mysql_real_connect(connection_, nullptr, nullptr, nullptr,
                            database_name, 0, nullptr, 0))
    {
        std::fprintf(stderr, "[DB] MySQL 连接失败：%s\n", mysql_error(connection_));
        return false;
    }
    if (mysql_autocommit(connection_, true) != 0)
    {
        std::fprintf(stderr, "[DB] 启用自动提交失败：%s\n", mysql_error(connection_));
        return false;
    }

    insert_ = mysql_stmt_init(connection_);
    if (insert_ == nullptr)
    {
        std::fprintf(stderr, "[DB] 创建插入语句失败：%s\n", mysql_error(connection_));
        return false;
    }
    const char sql[] = "INSERT INTO temperature_records "
                       "(device_id, sample_time, temperature) VALUES (?, ?, ?)";
    if (mysql_stmt_prepare(insert_, sql, sizeof(sql) - 1) != 0)
    {
        std::fprintf(stderr, "[DB] 准备插入语句失败：%s\n", mysql_stmt_error(insert_));
        return false;
    }
    std::printf("[DB] 已连接 MySQL 数据库 %s，插入语句已就绪\n", database_name);
    return true;
}

bool TemperatureDatabase::insert(TemperatureRecord &record)
{
    MYSQL_BIND fields[3]{};
    unsigned long id_length = std::strlen(record.device_id);
    unsigned long time_length = std::strlen(record.sample_time);

    fields[0].buffer_type = MYSQL_TYPE_STRING;
    fields[0].buffer = record.device_id;
    fields[0].buffer_length = id_length;
    fields[0].length = &id_length;

    fields[1].buffer_type = MYSQL_TYPE_STRING;
    fields[1].buffer = record.sample_time;
    fields[1].buffer_length = time_length;
    fields[1].length = &time_length;

    fields[2].buffer_type = MYSQL_TYPE_DOUBLE;
    fields[2].buffer = &record.temperature;

    if (mysql_stmt_bind_param(insert_, fields) || mysql_stmt_execute(insert_))
    {
        std::fprintf(stderr, "[DB] 写入失败：%s\n", mysql_stmt_error(insert_));
        return false;
    }
    return true;
}
