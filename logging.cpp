/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#include "logging.hpp"

// TODO: try to build witout import
#include <optional>

std::string level_to_string(LoggingLevel lvl) {
    switch (lvl) {
    case ERROR_L:
        return "ERROR";
    case WARNING_L:
        return "WARNING";
    case INFO_L:
        return "INFO";
    case DEBUG_L:
        return "DEBUG";
    }
    return "UNKNOWN";
}

void OutputLogging::set_output_enabled(bool enabled) { this->output_enabled = enabled; }

void OutputLogging::set_logging_level(LoggingLevel level) { this->level = level; }

void OutputLogging::set_logger(Logger* logger) { this->logger = logger; }

std::string OutputLogging::get_module_name() const {
    if (logger.has_value())
        return logger.value()->get_module_name();
    return {};
}

OutputLogging::OutputLogging(LoggingLevel _level) : level(_level) {};

std::ostream& OutputLogging::get_stream() {
    if (output_enabled) {
        return std::cerr;
    }
    return null_stream;
}

void Logger::update_logger_states() {
    error.set_output_enabled(level >= ERROR_L);
    warning.set_output_enabled(level >= WARNING_L);
    info.set_output_enabled(level >= INFO_L);
    debug.set_output_enabled(level >= DEBUG_L);
}

Logger::Logger(std::string module_name, std::optional<LoggingLevel> level)
    : error(ERROR_L), warning(WARNING_L), info(INFO_L), debug(DEBUG_L) {
    this->module_name = module_name;
    this->level = level.value_or(default_logging_level);
    update_logger_states();
    LoggingManager& lm = LoggingManager::get_logging_manager();
    lm.register_logger(this);
    error.set_logger(this);
    warning.set_logger(this);
    info.set_logger(this);
    debug.set_logger(this);
};

void Logger::set_logging_level(enum LoggingLevel level) {
    this->level = level;
    update_logger_states();
}

const std::string& Logger::get_module_name() const { return module_name; }

void LoggingManager::register_logger(Logger* logger) { this->loggers.push_back(logger); }

void LoggingManager::set_global_logging_level(LoggingLevel global_level) {
    default_logging_level = global_level;
    for (Logger* logger : loggers)
        logger->set_logging_level(global_level);
}

LoggingManager& LoggingManager::get_logging_manager() {
    static LoggingManager instance;
    return instance;
}
