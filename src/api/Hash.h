#pragma once

// MD5 (the BIOS catalog's hashes) and SHA-256 (the optional check of an upload), both streaming, so a 700 MB file is hashed block by block while it
// arrives and never sits in memory.

#include <cstddef>
#include <cstdint>
#include <string>

namespace api {

class Md5 {
public:
    Md5();
    void update(const void *data, size_t size);
    std::string finish();   // 32 lowercase hex digits; the object is not usable afterwards
private:
    void block(const unsigned char *p);
    uint32_t a_, b_, c_, d_;
    uint64_t length_ = 0;
    unsigned char buffer_[64];
    size_t used_ = 0;
};

class Sha256 {
public:
    Sha256();
    void update(const void *data, size_t size);
    std::string finish();   // 64 lowercase hex digits
private:
    void block(const unsigned char *p);
    uint32_t h_[8];
    uint64_t length_ = 0;
    unsigned char buffer_[64];
    size_t used_ = 0;
};

// The hash of a whole file; false when it cannot be read.
bool md5OfFile(const std::string &path, std::string &hex);
bool sha256OfFile(const std::string &path, std::string &hex);

}  // namespace api
