/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>
#include <Rocket/Base/Bundle.hpp>
#include <gtest/gtest.h>

using namespace Rocket;

static std::uint8_t const _data[] = { 1, 2, 3 };

static std::uint8_t const _scrambled[] = {
    0xD5, 0xCF, 0xE3, 0xC8, 0x68, 0x14, 0x5A, 0x66, 0xF0, 0xA2, 0xC0, 0x59,
    0xF9, 0x3E, 0x16, 0xB1, 0x9E, 0xBB, 0x02, 0xEB, 0x42, 0xD3, 0xB1
};

static std::filesystem::path _MakeDirectory(std::string const& name) {
    auto const path = (std::filesystem::temp_directory_path() / "Rocket.Bundle_Test" / name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);

    return path;
}

static void _WriteFile(std::filesystem::path const& path, std::string const& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

static std::string _Read(Bundle const& bundle, std::string const& path) {
    auto const bytes = bundle.readAll(path);

    return std::string(bytes.begin(), bytes.end());
}

static std::string _ErrorOf(std::function<void()> const& action) {
    auto message = std::string();

    try {
        action();
    } catch (std::exception const& e) {
        message = e.what();
    }

    return message;
}

TEST(Bundle, HasOnlyTheRootWhenEmpty) {
    auto bundle = Bundle();

    EXPECT_TRUE(bundle.exists("/"));
    EXPECT_TRUE(bundle.isDirectory("/"));
    EXPECT_FALSE(bundle.isFile("/"));
    EXPECT_FALSE(bundle.exists("/a.png"));
}

TEST(Bundle, FindsAMountedFile) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/Mushroom.png");

    EXPECT_TRUE(bundle.exists("/Images/Mushroom.png"));
    EXPECT_TRUE(bundle.isFile("/Images/Mushroom.png"));
    EXPECT_FALSE(bundle.isDirectory("/Images/Mushroom.png"));
}

TEST(Bundle, ImpliesTheDirectoriesAboveAFile) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/Sprites/Mushroom.png");

    EXPECT_TRUE(bundle.isDirectory("/Images"));
    EXPECT_TRUE(bundle.isDirectory("/Images/Sprites"));
    EXPECT_FALSE(bundle.isFile("/Images"));
    EXPECT_TRUE(bundle.exists("/Images"));
}

TEST(Bundle, DoesNotTakeANamePrefixForADirectory) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/Mushroom.png");

    EXPECT_FALSE(bundle.isDirectory("/Ima"));
    EXPECT_FALSE(bundle.isFile("/Images/Mush"));
}

TEST(Bundle, NormalizesPaths) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "config.json");
    bundle.mountData(_data, sizeof(_data), "Images//./Mushroom.png");

    EXPECT_TRUE(bundle.isFile("/config.json"));
    EXPECT_TRUE(bundle.isFile("config.json"));
    EXPECT_TRUE(bundle.isFile("/Images/Mushroom.png"));
    EXPECT_TRUE(bundle.isDirectory("Images/"));
    EXPECT_TRUE(bundle.isDirectory(""));
}

TEST(Bundle, ListsTheFilesAndDirectoriesDirectlyInside) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/config.json");
    bundle.mountData(_data, sizeof(_data), "/Images/Sprites/Mushroom.png");
    bundle.mountData(_data, sizeof(_data), "/Images/Sprites/Star.png");
    bundle.mountData(_data, sizeof(_data), "/Images/Background.png");

    EXPECT_EQ(bundle.list("/"), (std::vector<std::string>{ "/Images", "/config.json" }));
    EXPECT_EQ(bundle.list("/Images"), (std::vector<std::string>{ "/Images/Background.png", "/Images/Sprites" }));
    EXPECT_EQ(bundle.list("Images/Sprites/"), (std::vector<std::string>{ "/Images/Sprites/Mushroom.png", "/Images/Sprites/Star.png" }));
}

TEST(Bundle, ListsNothingForAFileOrAMissingPath) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/Mushroom.png");

    EXPECT_TRUE(bundle.list("/Images/Mushroom.png").empty());
    EXPECT_TRUE(bundle.list("/Sounds").empty());
    EXPECT_TRUE(bundle.list("/Ima").empty());
}

TEST(Bundle, TreesEveryFileUnderADirectory) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/config.json");
    bundle.mountData(_data, sizeof(_data), "/Images/Sprites/Mushroom.png");
    bundle.mountData(_data, sizeof(_data), "/Images/Background.png");

    EXPECT_EQ(
        bundle.tree("/"),
        (std::vector<std::string>{ "/Images/Background.png", "/Images/Sprites/Mushroom.png", "/config.json" })
    );
    EXPECT_EQ(bundle.tree("/Images"), (std::vector<std::string>{ "/Images/Background.png", "/Images/Sprites/Mushroom.png" }));
    EXPECT_TRUE(bundle.tree("/Images/Background.png").empty());
}

TEST(Bundle, MergesAPathMountedTwice) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/config.json");
    bundle.mountData(_data, sizeof(_data), "/config.json");

    EXPECT_EQ(bundle.list("/"), (std::vector<std::string>{ "/config.json" }));
    EXPECT_EQ(bundle.tree("/"), (std::vector<std::string>{ "/config.json" }));
}

TEST(Bundle, ReadsMountedDataAsACopy) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/data.bin");

    EXPECT_EQ(bundle.readAll("/data.bin"), (std::vector<std::uint8_t>{ 1, 2, 3 }));
    EXPECT_NE(bundle.readAll("/data.bin").data(), _data);
}

TEST(Bundle, ReadsAnEmptyFileAsAnEmptyVector) {
    auto const directory = _MakeDirectory("Empty");
    _WriteFile(directory / "empty.txt", "");

    auto bundle = Bundle();
    bundle.mountData(_data, 0, "/empty.bin");
    bundle.mountFile((directory / "empty.txt").string(), "/empty.txt");

    EXPECT_TRUE(bundle.readAll("/empty.bin").empty());
    EXPECT_TRUE(bundle.readAll("/empty.txt").empty());
}

TEST(Bundle, ReadsAMountedFile) {
    auto const directory = _MakeDirectory("File");
    _WriteFile(directory / "config.json", "{}");

    auto bundle = Bundle();
    bundle.mountFile((directory / "config.json").string(), "config.json");

    EXPECT_TRUE(bundle.isFile("/config.json"));
    EXPECT_EQ(_Read(bundle, "/config.json"), "{}");
}

TEST(Bundle, MountsEveryFileUnderADirectory) {
    auto const directory = _MakeDirectory("Directory");
    _WriteFile(directory / "a.txt", "a");
    _WriteFile(directory / "Images" / "Sprites" / "b.txt", "b");
    std::filesystem::create_directories(directory / "Nothing");

    auto bundle = Bundle();
    bundle.mountDirectory(directory.string(), "/Res");

    EXPECT_EQ(bundle.tree("/"), (std::vector<std::string>{ "/Res/Images/Sprites/b.txt", "/Res/a.txt" }));
    EXPECT_FALSE(bundle.exists("/Res/Nothing"));
    EXPECT_EQ(_Read(bundle, "/Res/Images/Sprites/b.txt"), "b");
}

TEST(Bundle, MountsADirectoryAtTheRoot) {
    auto const directory = _MakeDirectory("Root");
    _WriteFile(directory / "a.txt", "a");

    auto bundle = Bundle();
    bundle.mountDirectory(directory.string(), "/");

    EXPECT_EQ(bundle.tree("/"), (std::vector<std::string>{ "/a.txt" }));
}

TEST(Bundle, ReadsTheFileMountedLast) {
    auto const directory = _MakeDirectory("Overlap");
    _WriteFile(directory / "config.json", "disk");

    auto const embedded = std::string("embedded");
    auto bundle = Bundle();
    bundle.mountData(reinterpret_cast<std::uint8_t const*>(embedded.data()), embedded.size(), "/config.json");
    bundle.mountDirectory(directory.string(), "/");

    EXPECT_EQ(_Read(bundle, "/config.json"), "disk");
}

TEST(Bundle, ShowsTheEarlierFileAgainAfterUnmountingTheLaterOne) {
    auto const first = std::string("first");
    auto const second = std::string("second");
    auto bundle = Bundle();
    bundle.mountData(reinterpret_cast<std::uint8_t const*>(first.data()), first.size(), "/a.txt");
    bundle.mountData(reinterpret_cast<std::uint8_t const*>(second.data()), second.size(), "/a.txt");

    bundle.unmountFile("a.txt");
    EXPECT_EQ(_Read(bundle, "/a.txt"), "first");

    bundle.unmountFile("/a.txt");
    EXPECT_FALSE(bundle.exists("/a.txt"));
}

TEST(Bundle, RefusesToReadWhatIsNotMounted) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/a.png");

    EXPECT_EQ(_ErrorOf([&]{ bundle.readAll("missing.png"); }), "Failed to read file: File not found: /missing.png");
    EXPECT_EQ(_ErrorOf([&]{ bundle.readAll("/Images"); }), "Failed to read file: File not found: /Images");
}

TEST(Bundle, RefusesToReadAFileRemovedFromDisk) {
    auto const directory = _MakeDirectory("Removed");
    _WriteFile(directory / "a.txt", "a");

    auto bundle = Bundle();
    bundle.mountFile((directory / "a.txt").string(), "/a.txt");
    std::filesystem::remove(directory / "a.txt");

    EXPECT_EQ(_ErrorOf([&]{ bundle.readAll("/a.txt"); }), "Failed to read file: /a.txt");
}

TEST(Bundle, WritesAFileOnDisk) {
    auto const directory = _MakeDirectory("Write");
    _WriteFile(directory / "a.txt", "a longer first text");

    auto bundle = Bundle();
    bundle.mountDirectory(directory.string(), "/");
    bundle.writeAll("a.txt", { 'n', 'e', 'w' });

    EXPECT_EQ(_Read(bundle, "/a.txt"), "new");

    auto other = Bundle();
    other.mountFile((directory / "a.txt").string(), "/b.txt");

    EXPECT_EQ(_Read(other, "/b.txt"), "new");
}

TEST(Bundle, WritesMountedDataIntoMemoryOfItsOwn) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/data.bin");

    {
        auto const written = std::vector<std::uint8_t>{ 9, 8, 7, 6 };
        bundle.writeAll("/data.bin", written);
    }

    EXPECT_EQ(bundle.readAll("/data.bin"), (std::vector<std::uint8_t>{ 9, 8, 7, 6 }));
    EXPECT_EQ(_data[0], 1);

    bundle.mountData(_data, sizeof(_data), "/other.bin");
    EXPECT_EQ(bundle.readAll("/data.bin"), (std::vector<std::uint8_t>{ 9, 8, 7, 6 }));

    bundle.writeAll("/data.bin", {});
    EXPECT_TRUE(bundle.readAll("/data.bin").empty());
}

TEST(Bundle, WritesScrambledDataAsItIs) {
    auto bundle = Bundle();
    bundle.mountData(_scrambled, sizeof(_scrambled), "/hello.txt", 0x0123456789ABCDEFull);
    bundle.writeAll("/hello.txt", { 'p', 'l', 'a', 'i', 'n' });

    EXPECT_EQ(_Read(bundle, "/hello.txt"), "plain");
    EXPECT_EQ(_scrambled[0], 0xD5);
}

TEST(Bundle, WritesTheFileMountedLast) {
    auto const directory = _MakeDirectory("WriteLast");
    _WriteFile(directory / "a.txt", "disk");

    auto bundle = Bundle();
    bundle.mountFile((directory / "a.txt").string(), "/a.txt");
    bundle.mountData(_data, sizeof(_data), "/a.txt");
    bundle.writeAll("/a.txt", { 'n', 'e', 'w' });

    EXPECT_EQ(_Read(bundle, "/a.txt"), "new");

    bundle.unmountFile("/a.txt");
    EXPECT_EQ(_Read(bundle, "/a.txt"), "disk");
}

TEST(Bundle, RefusesToWriteWhatIsNotMounted) {
    auto bundle = Bundle();
    bundle.mountData(_data, sizeof(_data), "/Images/a.png");

    EXPECT_EQ(_ErrorOf([&]{ bundle.writeAll("missing.png", {}); }), "Failed to write file: File not found: /missing.png");
    EXPECT_EQ(_ErrorOf([&]{ bundle.writeAll("/Images", {}); }), "Failed to write file: File not found: /Images");
}

TEST(Bundle, RefusesToWriteAFileItCannotOpen) {
    auto const directory = _MakeDirectory("Unwritable");
    _WriteFile(directory / "Sub" / "a.txt", "a");

    auto bundle = Bundle();
    bundle.mountFile((directory / "Sub" / "a.txt").string(), "/a.txt");
    std::filesystem::remove_all(directory / "Sub");

    EXPECT_EQ(_ErrorOf([&]{ bundle.writeAll("/a.txt", { 1 }); }), "Failed to write file: /a.txt");
}

TEST(Bundle, RefusesToMountWhatIsNotOnDisk) {
    auto const directory = _MakeDirectory("Missing");
    _WriteFile(directory / "a.txt", "a");
    auto const missing = (directory / "missing").string();
    auto const file = (directory / "a.txt").string();

    auto bundle = Bundle();

    EXPECT_EQ(_ErrorOf([&]{ bundle.mountFile(missing, "/a"); }), "Failed to mount file: " + missing);
    EXPECT_EQ(_ErrorOf([&]{ bundle.mountFile(directory.string(), "/a"); }), "Failed to mount file: " + directory.string());
    EXPECT_EQ(_ErrorOf([&]{ bundle.mountDirectory(missing, "/a"); }), "Failed to mount directory: " + missing);
    EXPECT_EQ(_ErrorOf([&]{ bundle.mountDirectory(file, "/a"); }), "Failed to mount directory: " + file);
}

TEST(Bundle, RefusesToUnmountWhatIsNotMounted) {
    auto bundle = Bundle();

    EXPECT_EQ(_ErrorOf([&]{ bundle.unmountFile("a.txt"); }), "Failed to unmount file: /a.txt");
}

TEST(Bundle, UnscramblesDataScrambledByTheBuildScript) {
    auto bundle = Bundle();
    bundle.mountData(_scrambled, sizeof(_scrambled), "/hello.txt", 0x0123456789ABCDEFull);

    EXPECT_EQ(_Read(bundle, "/hello.txt"), "Hello, scrambled world!");
    EXPECT_EQ(_scrambled[0], 0xD5);
}

TEST(Bundle, ReadsScrambledDataAsIsWithoutAKey) {
    auto bundle = Bundle();
    bundle.mountData(_scrambled, sizeof(_scrambled), "/hello.txt");

    EXPECT_EQ(bundle.readAll("/hello.txt"), (std::vector<std::uint8_t>(_scrambled, (_scrambled + sizeof(_scrambled)))));
}

TEST(ScrambleData, MatchesTheBuildScript) {
    auto const text = std::string("Hello, scrambled world!");
    auto data = std::vector<std::uint8_t>(text.begin(), text.end());

    ScrambleData(data, 0x0123456789ABCDEFull);

    EXPECT_EQ(data, (std::vector<std::uint8_t>(_scrambled, (_scrambled + sizeof(_scrambled)))));
}

TEST(UnscrambleData, UndoesScrambleData) {
    auto const original = std::vector<std::uint8_t>(_data, (_data + sizeof(_data)));
    auto data = original;

    ScrambleData(data, 42);
    EXPECT_NE(data, original);

    UnscrambleData(data, 42);
    EXPECT_EQ(data, original);
}

TEST(ScrambleData, LeavesNothingAsNothing) {
    auto data = std::vector<std::uint8_t>();

    ScrambleData(data, 42);

    EXPECT_TRUE(data.empty());
}
