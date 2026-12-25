// Log file, error messages and crash reports. Nothing in the game may fail silently.
#pragma once
#include <string>

namespace gcs {

#if defined(__GNUC__)
#define GCS_PRINTF(a, b) __attribute__((format(__MINGW_PRINTF_FORMAT, a, b)))
#else
#define GCS_PRINTF(a, b)
#endif

namespace log {
void open(bool console); // <save folder>/log.txt; the previous one is kept as log_old.txt
void close();
void info(const char* format, ...) GCS_PRINTF(1, 2);
void warn(const char* format, ...) GCS_PRINTF(1, 2);
void error(const char* format, ...) GCS_PRINTF(1, 2);
} // namespace log

// Writes the message to the log, shows it in a window and ends the program
[[noreturn]] void fatal(const std::string& message);
// Tests run without anybody to press OK
void setQuietErrors(bool quiet);
// An unexpected crash writes crash.dmp and a report with the place in the program, then tells the player where they are
void installCrashHandler();

std::string format(const char* format, ...) GCS_PRINTF(1, 2);

} // namespace gcs
