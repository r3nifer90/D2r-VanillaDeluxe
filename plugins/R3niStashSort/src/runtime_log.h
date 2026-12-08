#pragma once
#include "platform.h"
namespace RuntimeLog {
#ifndef STASH_SORT_TEST
inline HMODULE module=nullptr;
#endif
inline void open() noexcept {}
inline void close() noexcept {}
inline void write(const char*) noexcept {}
}
