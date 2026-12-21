#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace kotoba {

class Sha256 {
 public:
  Sha256();
  void update(const void* data, size_t size);
  // Returns the lowercase hexadecimal digest. The object must not be reused.
  std::string hex_digest();

 private:
  void transform(const uint8_t* block);

  uint32_t state_[8];
  uint64_t length_ = 0;
  uint8_t buffer_[64];
  size_t buffered_ = 0;
  bool finished_ = false;
};

// Streams a file through SHA-256. Returns false when the file is unreadable.
bool sha256_file(const std::filesystem::path& path, std::string& hex, std::string& failure);

std::string sha256_hex(const std::string& bytes);

}  // namespace kotoba
