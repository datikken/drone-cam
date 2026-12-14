#pragma once

#include <cstdio>
#include <string>

/* Copy a file with a streaming read/write loop. Returns true on success. */
inline bool copy_file(const std::string &src_path, const std::string &dst_path)
{
    FILE *src = std::fopen(src_path.c_str(), "rb");
    if (!src)
        return false;

    FILE *dst = std::fopen(dst_path.c_str(), "wb");
    if (!dst) {
        std::fclose(src);
        return false;
    }

    char buf[65536];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof(buf), src)) > 0) {
        if (std::fwrite(buf, 1, n, dst) != n) {
            ok = false;
            break;
        }
    }
    if (std::ferror(src))
        ok = false;

    std::fclose(src);
    if (std::fclose(dst) != 0)
        ok = false;
    return ok;
}
