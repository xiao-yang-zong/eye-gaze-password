#pragma once
#include <string>

// 【E5 密码安全】SHA-256 哈希（FIPS 180-4），纯 C++ 实现，不依赖 OpenCV。
// 返回 64 个小写十六进制字符。
std::string sha256Hex(const std::string& data);
