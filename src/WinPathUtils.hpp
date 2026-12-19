#pragma once
// Helpers so non-ASCII Windows paths (Cyrillic, CJK, etc.) survive Win32 + FFmpeg.
// Internally every path is kept as UTF-8 (std::string) or std::filesystem::path and converted to
// UTF-16 only at the Win32 boundary (CreateProcessW / CreateFileW / SearchPathW...).
#include <windows.h>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>

inline std::wstring srUtf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// std::filesystem::path string() uses the ANSI code page; u8string() is always UTF-8.
inline std::string srPathUtf8(std::filesystem::path const& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

// Geode's asp::fs::Path::string() is UTF-8; build a std::filesystem::path without ANSI loss.
inline std::filesystem::path srFsPathFromUtf8(std::string_view utf8) {
    return std::filesystem::path(srUtf8ToWide(utf8));
}

// Base64 + UTF-16LE encoding for PowerShell -EncodedCommand so non-ASCII paths never touch the ANSI code page.
inline std::string srBase64Encode(unsigned char const* data, size_t len) {
    static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTable[(v >> 18) & 0x3F]);
        out.push_back(kTable[(v >> 12) & 0x3F]);
        out.push_back(i + 1 < len ? kTable[(v >> 6) & 0x3F] : '=');
        out.push_back(i + 2 < len ? kTable[v & 0x3F] : '=');
    }
    return out;
}

inline std::wstring srPowerShellEncodedCommand(std::wstring const& script) {
    std::vector<unsigned char> utf16le;
    utf16le.reserve(script.size() * 2);
    for (wchar_t ch : script) {
        uint16_t u = static_cast<uint16_t>(ch);
        utf16le.push_back(static_cast<unsigned char>(u & 0xFF));
        utf16le.push_back(static_cast<unsigned char>((u >> 8) & 0xFF));
    }
    std::string b64 = srBase64Encode(utf16le.data(), utf16le.size());
    return L"powershell.exe -NoProfile -NonInteractive -EncodedCommand " + srUtf8ToWide(b64);
}
