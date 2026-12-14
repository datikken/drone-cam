#include "TestHarness.h"
#include "FileUtils.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

void registerFileUtilsTests(TestRegistry &r)
{
    r.add("file utils: copy round-trips content", []() {
        const std::string src = "dronecam_test_src.bin";
        const std::string dst = "dronecam_test_dst.bin";
        std::remove(src.c_str());
        std::remove(dst.c_str());

        {
            std::ofstream out(src, std::ios::binary);
            out << "hello drone cam\nsecond line\n";
        }

        ASSERT_TRUE(copy_file(src, dst));

        std::ifstream in(dst, std::ios::binary);
        const std::string content((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
        ASSERT_EQ(content, std::string("hello drone cam\nsecond line\n"));

        std::remove(src.c_str());
        std::remove(dst.c_str());
    });

    r.add("file utils: copy missing source fails", []() {
        ASSERT_FALSE(copy_file("dronecam_does_not_exist.bin",
                               "dronecam_unused_out.bin"));
    });

    r.add("file utils: copy to missing directory fails", []() {
        const std::string src = "dronecam_test_src.bin";
        {
            std::ofstream out(src, std::ios::binary);
            out << "data";
        }

        ASSERT_FALSE(copy_file(src, "dronecam_no_such_dir/out.bin"));

        std::remove(src.c_str());
    });
}
