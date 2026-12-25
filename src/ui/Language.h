// Greek or English
#pragma once
#include <string>

namespace gcs {

struct Language {
    static inline int now = 0; // 0 Greek, 1 English
};
inline std::string tr(const char* greek, const char* english) { return Language::now == 0 ? greek : english; }

} // namespace gcs
