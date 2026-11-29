#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <utility>
#define IRAM_ATTR
#define DRAM_ATTR
#define DMA_ATTR
using SemaphoreHandle_t = void*;
using QueueHandle_t = void*;
inline void* ps_malloc(size_t size) { return std::malloc(size); }
inline void* ps_calloc(size_t count, size_t size) { return std::calloc(count, size); }
struct SerialStub {
    template <typename... T> void printf(const char* format, T... args) { std::printf(format, args...); }
};
inline SerialStub Serial;
