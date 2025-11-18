/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#pragma once

#include <iostream>
#include <list>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>

template <class charT, class traits>
class basic_NullStream : public std::basic_ostream<charT, traits> {
  public:
    basic_NullStream() : std::basic_ostream<charT, traits>(nullptr) {}
};
using NullStream = basic_NullStream<char, std::char_traits<char>>;

enum LoggingLevel { ERROR_L, WARNING_L, INFO_L, DEBUG_L };

// default logging level may be overriden by global logging level
inline LoggingLevel default_logging_level = WARNING_L;

std::string level_to_string(LoggingLevel lvl);

class Logger;

class OutputLogging {
  private:
    LoggingLevel level;
    bool output_enabled;
    NullStream null_stream;
    void set_output_enabled(bool enabled);
    std::optional<Logger*> logger;
    friend class Logger;
    template <typename T> std::string output_to_string(T output_to_log);
    void set_logging_level(LoggingLevel level);
    void set_logger(Logger* logger);
    std::string get_module_name() const;

  public:
    OutputLogging(LoggingLevel _level);
    std::ostream& get_stream();
    template <typename T> std::ostream& operator<<(T output_to_log);
};

class Logger {
  private:
    LoggingLevel level;
    std::string module_name;
    void update_logger_states();

  public:
    OutputLogging error, warning, info, debug;
    Logger(const std::string module_name, std::optional<LoggingLevel> level);
    void set_logging_level(LoggingLevel level);
    const std::string& get_module_name() const;
};

class LoggingManager { // must be global and singleton
  private:
    std::list<Logger*> loggers;
    LoggingManager() = default;
    LoggingManager(const LoggingManager&) = delete;
    LoggingManager& operator=(const LoggingManager&) = delete;

  public:
    static LoggingManager& get_logging_manager();
    void register_logger(Logger* logger);
    void set_global_logging_level(LoggingLevel global_level);
};

template <typename T> std::string OutputLogging::output_to_string(T output_to_log) {
    // Форматируем префикс: [УРОВЕНЬ] [МОДУЛЬ] Сообщение:
    std::stringstream string_buffer;
    string_buffer << "[" << level_to_string(this->level) << "] [" << get_module_name() << "] "
                  << output_to_log;
    return string_buffer.str();
}

template <typename T> std::ostream& OutputLogging::operator<<(T output_to_log) {
    if (output_enabled) {
        return std::cerr << output_to_string(output_to_log);
    }
    return null_stream;
}
