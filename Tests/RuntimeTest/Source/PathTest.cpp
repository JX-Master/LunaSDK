/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file PathTest.cpp
* @author JXMaster
* @date 2020/8/16
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Serialization.hpp>

namespace Luna
{
    void path_test()
    {
        {
            // Path object.
            const char* s1 = "C:/Sample Dir/Sample File.txt";
            const char* s2 = "/Sample Dir/Sample File.txt";
            const char* s3 = "Sample Dir/Sample Dir2";

            // create and compare.
            Path p1(s1);
            Path p2(s1);
            Path p3(s2);
            Path p4(s3);
            lutest(p1 == p2);
            lutest(p1 != p3);

            // assign().
            Path p5;
            p5.assign(p1);
            lutest(p5 == p1);

            // assign() with strings.
            p2.assign(s2);
            lutest(p1 != p2);
            lutest(p2 == p3);
            lutest(p1.hash_code() != p2.hash_code());
            lutest(p2.hash_code() == p3.hash_code());

            // iterate.
            lutest(p1.size() == 2);
            lutest(p2.size() == 2);
            lutest(p3.size() == 2);
            lutest(p1[0] == Name("Sample Dir"));
            lutest(p1[1] == Name("Sample File.txt"));
            lutest(p3[0] == Name("Sample Dir"));
            lutest(p3[1] == Name("Sample File.txt"));

            // attributes.
            lutest(p1.valid());
            lutest(p3.valid());
            lutest(p4.valid());
            lutest(test_flags(p1.flags(), PathFlag::absolute));
            lutest(test_flags(p3.flags(), PathFlag::absolute));
            lutest(!test_flags(p4.flags(), PathFlag::absolute));
            lutest(test_flags(p4.flags(), PathFlag::relative));

            lutest(p1.root() == Name("C:"));
            lutest(!p3.root());
            lutest(!p4.root());

            // encode.
            auto str1 = p1.encode();
            auto str2 = p3.encode();
            auto str3 = p4.encode();
            lutest(!strcmp(str1.c_str(), s1));
            lutest(!strcmp(str2.c_str(), s2));
            lutest(!strcmp(str3.c_str(), s3));
        }
        

        {
            // Path object.
            // filename
            // extension
            const char* s1 = "C:/Sample Dir/Sample File.txt";
            const char* s2 = "/Sample Dir/Sample File.TXT";
            Path p1(s1);
            Path p2(s2);
            lutest(p1 != p2);
            Name ext1 = p1.extension();
            Name ext2 = p2.extension();
            lutest(ext1 == ext2);
            lutest(ext1 == Name("txt"));
            Name filename1 = p1.filename();
            Name filename2 = p2.filename();
            lutest(filename1 == filename2);
            lutest(filename1 == Name("Sample File"));
        }

        {
            // Path object.
            // is_subpath_of
            // relative_to

            const char* s1 = "C:/Sample Dir/Sample File.txt";
            const char* s2 = "D:/Sample Dir/Sample File.txt";
            const char* s3 = "C:/Sample Dir/";
            const char* s4 = "Sample Dir";
            const char* s5 = "C:/Sample Dir/Same Dir2";
            Path p1(s1);
            Path p2(s2);
            Path p3(s3);
            Path p4(s4);
            Path p5(s5);

            lutest(p1.is_subpath_of(p3));
            lutest(p1.is_subpath_of(p4));
            lutest(!p2.is_subpath_of(p3));
            lutest(p2.is_subpath_of(p4));

            Path r1;
            Path r2;
            Path r3;
            r1.assign_relative(p1, p3);    // ..
            r2.assign_relative(p3, p1);    // Sample File.txt
            r3.assign_relative(p3, p5);    // Same Dir2

            auto rs1 = r1.encode();
            auto rs2 = r2.encode();
            auto rs3 = r3.encode();
            lutest(!strcmp(rs1.c_str(), "C:.."));
            lutest(!strcmp(rs2.c_str(), "C:Sample File.txt"));
            lutest(!strcmp(rs3.c_str(), "C:Same Dir2"));
        }

        {
            // Unset path vs current directory path.
            Path unset_default;
            Path unset_empty("");
            Path unset_null((const c8*)nullptr);
            Path unset_zero_len("abc", 0);
            lutest(!unset_default.valid());
            lutest(!unset_empty.valid());
            lutest(!unset_null.valid());
            lutest(!unset_zero_len.valid());
            lutest(unset_default.flags() == PathFlag::none);
            lutest(unset_default.size() == 0);
            lutest(!strcmp(unset_default.encode().c_str(), ""));
            lutest(unset_default == unset_empty);
            lutest(unset_default == unset_null);
            lutest(unset_default == unset_zero_len);

            Path dot(".");
            Path dot_slash("./");
            Path collapsed("a/..");
            lutest(dot.valid());
            lutest(dot_slash.valid());
            lutest(collapsed.valid());
            lutest(dot.flags() == PathFlag::relative);
            lutest(dot.size() == 0);
            lutest(!strcmp(dot.encode().c_str(), "."));
            lutest(dot != unset_default);
            lutest(dot == dot_slash);
            lutest(dot == collapsed);

            // Root paths.
            Path root_unix("/");
            Path root_win("C:/");
            Path root_win_rel("C:");
            Path root_win_dot("C:.");
            lutest(root_unix.valid() && root_unix.flags() == PathFlag::absolute && root_unix.size() == 0 && !strcmp(root_unix.encode().c_str(), "/"));
            lutest(root_win.valid() && root_win.flags() == PathFlag::absolute && root_win.size() == 0 && !strcmp(root_win.encode().c_str(), "C:/"));
            lutest(root_win_rel.valid() && root_win_rel.flags() == PathFlag::relative && root_win_rel.size() == 0 && !strcmp(root_win_rel.encode().c_str(), "C:."));
            lutest(root_win_dot.valid() && root_win_dot.flags() == PathFlag::relative && root_win_dot.size() == 0 && !strcmp(root_win_dot.encode().c_str(), "C:."));

            // clear() vs reset().
            Path abs_path("C:/a/b");
            abs_path.clear();
            lutest(abs_path.valid());
            lutest(abs_path.root() == Name("C:"));
            lutest(abs_path.flags() == PathFlag::absolute);
            lutest(abs_path.size() == 0);
            lutest(!strcmp(abs_path.encode().c_str(), "C:/"));
            abs_path.reset();
            lutest(!abs_path.valid());
            lutest(abs_path.root().empty());
            lutest(abs_path.flags() == PathFlag::none);
            lutest(abs_path.size() == 0);
            lutest(!strcmp(abs_path.encode().c_str(), ""));

            Path rel_path("a/b");
            rel_path.clear();
            lutest(rel_path.valid());
            lutest(rel_path.flags() == PathFlag::relative);
            lutest(rel_path.size() == 0);
            lutest(!strcmp(rel_path.encode().c_str(), "."));
            rel_path.reset();
            lutest(!rel_path.valid());
            lutest(rel_path.flags() == PathFlag::none);
            lutest(!strcmp(rel_path.encode().c_str(), ""));

            // Invariant promotion on push_back and append.
            Path promoted_push;
            promoted_push.push_back(Name("a"));
            lutest(promoted_push.valid());
            lutest(promoted_push == Path("a"));

            Path promoted_append;
            promoted_append.append(Path("a/b"));
            lutest(promoted_append.valid());
            lutest(promoted_append == Path("a/b"));

            Path unpromoted_append;
            unpromoted_append.append(Path("."));
            lutest(!unpromoted_append.valid());
            lutest(unpromoted_append.flags() == PathFlag::none);

            // pop_back preserves absolute/relative flag.
            Path pop_rel("a");
            pop_rel.pop_back();
            lutest(pop_rel == Path("."));
            Path pop_abs("/a");
            pop_abs.pop_back();
            lutest(pop_abs == Path("/"));

            // assign_relative of identical paths yields relative empty-node path.
            Path same_win("C:/dir");
            Path self_rel;
            self_rel.assign_relative(same_win, same_win);
            lutest(self_rel.valid());
            lutest(self_rel.flags() == PathFlag::relative);
            lutest(self_rel.size() == 0);
            lutest(!strcmp(self_rel.encode().c_str(), "C:."));

            Path same_plain("dir");
            self_rel.assign_relative(same_plain, same_plain);
            lutest(self_rel.valid());
            lutest(self_rel.flags() == PathFlag::relative);
            lutest(self_rel.size() == 0);
            lutest(!strcmp(self_rel.encode().c_str(), "."));

            // Distinct hashes for unset, relative dot, and absolute root.
            lutest(unset_default.hash_code() != dot.hash_code());
            lutest(dot.hash_code() != root_unix.hash_code());
            lutest(unset_default.hash_code() != root_unix.hash_code());

            // Serialization round-trip.
            Path round_trip_cases[] = { Path(), Path("."), Path("a/b"), Path("/") };
            const char* expected_strings[] = { "", ".", "a/b", "/" };
            for (usize i = 0; i < 4; ++i)
            {
                auto serialized = serialize(round_trip_cases[i]);
                lutest(succeeded(serialized));
                lutest(!strcmp(serialized.get().c_str(), expected_strings[i]));
                Path deserialized;
                lutest(succeeded(deserialize(deserialized, serialized.get())));
                lutest(deserialized == round_trip_cases[i]);
                lutest(deserialized.valid() == round_trip_cases[i].valid());
            }
        }
    }
}