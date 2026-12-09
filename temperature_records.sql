CREATE TABLE IF NOT EXISTS temperature_records (
    id BIGINT UNSIGNED NOT NULL AUTO_INCREMENT PRIMARY KEY,
    device_id VARCHAR(31) NOT NULL,
    sample_time DATETIME NOT NULL,
    temperature DOUBLE NOT NULL,
    INDEX device_sample_time (device_id, sample_time)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
