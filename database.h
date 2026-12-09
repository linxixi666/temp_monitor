#ifndef TEMP_MONITOR_DATABASE_H
#define TEMP_MONITOR_DATABASE_H

#include <mysql/mysql.h>

struct TemperatureRecord
{
    char device_id[32];
    char sample_time[20];
    double temperature;
};

class TemperatureDatabase
{
public:
    TemperatureDatabase() = default;
    ~TemperatureDatabase();
    TemperatureDatabase(const TemperatureDatabase &) = delete;
    TemperatureDatabase &operator=(const TemperatureDatabase &) = delete;

    bool open(const char *config_file, const char *database_name);
    bool insert(TemperatureRecord &record);

private:
    MYSQL *connection_ = nullptr;
    MYSQL_STMT *insert_ = nullptr;
};

#endif
