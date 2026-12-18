#include "../labs/split.hpp"
#include <iostream>
#include <string>

int main() try {
    unsigned passed = 0;
    auto check = [&](bool ok, const char* name) {
        if (!ok) throw std::runtime_error(name);
        std::cout << "PASS " << name << '\n';
        ++passed;
    };
    bool rejected = false;
    try { split_read(12, 0, 1, 0); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected, "invalid chunk size");
    check(split_read(12, 1, 0, 4).empty(), "empty read");
    check(split_read(12, 12, 1, 4).empty() && split_read(12, 13, 1, 4).empty(), "EOF");

    auto expect = [&](const char* name, std::uint64_t size, std::uint64_t start,
                      std::uint64_t len, std::uint64_t block, std::vector<Piece> wanted) {
        auto pieces = split_read(size, start, len, block);
        if (pieces.size() != wanted.size()) throw std::runtime_error(std::string(name) + ": count");
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            auto a = pieces[i], b = wanted[i];
            if (a.chunk != b.chunk || a.offset != b.offset || a.length != b.length ||
                a.destination != b.destination)
                throw std::runtime_error(std::string(name) + ": piece " + std::to_string(i));
        }
        check(true, name);
    };
    expect("one block", 12, 5, 2, 4, {{1,1,2,0}});
    expect("exact boundary", 12, 4, 4, 4, {{1,0,4,0}});
    expect("short final block", 10, 7, 9, 4, {{1,3,1,0},{2,0,2,1}});
    expect("overflow-safe", UINT64_MAX, UINT64_MAX-2, 9, 4, {{UINT64_MAX/4,1,2,0}});
    constexpr unsigned M = 1u << 20;
    expect("three pieces", 12*M, 3*M, 6*M, 4*M, {{0,3*M,M,0},{1,0,4*M,M},{2,0,M,5*M}});

    const std::string chunks[] = {"ABCD", "EFGH", "IJKL"};
    std::string result(6, '?');
    auto parts = split_read(12, 3, 6, 4);
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        if (it->chunk >= 3 || it->offset > 4 || it->length > 4-it->offset ||
            it->destination > 6 || it->length > 6-it->destination)
            throw std::runtime_error("piece outside buffer");
        result.replace(it->destination, it->length, chunks[it->chunk], it->offset, it->length);
    }
    check(result == "DEFGHI", "reverse completion -> DEFGHI");
    std::cout << passed << " checks passed\n";
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
