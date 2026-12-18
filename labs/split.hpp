#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

struct Piece {
    std::uint64_t chunk, offset, length, destination;
};

inline std::vector<Piece> split_read(std::uint64_t file_size, std::uint64_t start,
                                     std::uint64_t length, std::uint64_t chunk_size) {
    if (!chunk_size) throw std::invalid_argument("zero chunk size");
    if (start >= file_size || !length) return {};
    // TODO: 从 start 开始，每次取到本块末尾或有效请求末尾。所有单位都是字节。
    throw std::logic_error("TODO: implement split_read in labs/split.hpp");
}
