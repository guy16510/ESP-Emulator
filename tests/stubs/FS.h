#pragma once
#include <vector>
#include <cstdint>
#include <algorithm>
#include <utility>
class File {
    std::vector<uint8_t> data;
    size_t offset = 0;
public:
    File() = default;
    explicit File(std::vector<uint8_t> bytes) : data(std::move(bytes)) {}
    explicit operator bool() const { return !data.empty(); }
    size_t size() const { return data.size(); }
    bool seek(size_t position) { if (position > size()) return false; offset = position; return true; }
    size_t read(uint8_t* out, size_t count) {
        const size_t actual = std::min(count, size() - offset);
        if (actual) std::copy_n(data.data() + offset, actual, out);
        offset += actual;
        return actual;
    }
};
