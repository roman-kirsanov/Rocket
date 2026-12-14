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
#include <memory>
#include <string>
#include <system_error>
#include <vector>
#include <Rocket/Base/Storage.hpp>
#include <gtest/gtest.h>

using namespace Rocket;

static std::uint8_t const _data[] = { 1, 2, 3 };

static std::uint8_t const _scrambled[] = {
    0xD5, 0xCF, 0xE3, 0xC8, 0x68, 0x14, 0x5A, 0x66, 0xF0, 0xA2, 0xC0, 0x59,
    0xF9, 0x3E, 0x16, 0xB1, 0x9E, 0xBB, 0x02, 0xEB, 0x42, 0xD3, 0xB1
};

static std::filesystem::path _MakeDirectory(std::string const& name) {
    auto const path = (std::filesystem::temp_directory_path() / "Rocket.Storage_Test" / name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);

    return path;
}

static void _WriteFile(std::filesystem::path const& path, std::string const& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

static std::string _ReadFile(std::filesystem::path const& path) {
    auto file = std::ifstream(path, std::ios::binary);

    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

static void _Put(Storage& storage, std::string const& path, std::string const& text) {
    storage.put(path, std::vector<std::uint8_t>(text.begin(), text.end()));
}

static std::string _Get(Storage const& storage, std::string const& path) {
    auto const bytes = storage.get(path);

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

class StorageModes : public ::testing::TestWithParam<bool> {
protected:
    std::unique_ptr<Storage> make() {
        if (GetParam()) {
            auto const name = std::string(::testing::UnitTest::GetInstance()->current_test_info()->name());

            return std::make_unique<Storage>(_MakeDirectory(name.substr(0, name.find('/'))).string());
        }

        return std::make_unique<Storage>();
    }
};

INSTANTIATE_TEST_SUITE_P(Storage, StorageModes, ::testing::Bool(), [](auto const& info) {
    return std::string(info.param ? "OnDisk" : "InMemory");
});

TEST_P(StorageModes, StartsWithNoFiles) {
    auto const storage = make();

    EXPECT_FALSE(storage->exists("/"));
    EXPECT_FALSE(storage->exists("/a.txt"));
    EXPECT_TRUE(storage->list("/").empty());
    EXPECT_TRUE(storage->list("/", StorageListMode::Direct).empty());
    EXPECT_EQ(_ErrorOf([&]{ storage->get("a.txt"); }), "Failed to get file: File not found: /a.txt");
}

TEST_P(StorageModes, GetsWhatWasPut) {
    auto const storage = make();

    _Put(*storage, "Levels//./Street.json", "first");
    EXPECT_TRUE(storage->exists("/Levels/Street.json"));
    EXPECT_FALSE(storage->exists("/Levels"));
    EXPECT_EQ(_Get(*storage, "Levels/Street.json"), "first");

    _Put(*storage, "/Levels/Street.json", "a second, longer text");
    EXPECT_EQ(_Get(*storage, "/Levels/Street.json"), "a second, longer text");

    _Put(*storage, "/Levels/Street.json", "");
    EXPECT_TRUE(storage->exists("/Levels/Street.json"));
    EXPECT_TRUE(storage->get("/Levels/Street.json").empty());
}

TEST_P(StorageModes, KeepsItsOwnCopyOfWhatWasPut) {
    auto const storage = make();

    {
        auto const bytes = std::vector<std::uint8_t>{ 9, 8, 7 };
        storage->put("/data.bin", bytes);
    }

    EXPECT_EQ(storage->get("/data.bin"), (std::vector<std::uint8_t>{ 9, 8, 7 }));
}

TEST_P(StorageModes, ListsEveryFileUnderADirectory) {
    auto const storage = make();

    _Put(*storage, "/b.txt", "b");
    _Put(*storage, "/Images/Logo.png", "logo");
    _Put(*storage, "/Images/Sprites/Mushroom.png", "mushroom");
    _Put(*storage, "/Images/Sprites/Deep/Root.png", "root");
    _Put(*storage, "/ImagesOther/a.png", "a");

    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{
        "/Images/Logo.png",
        "/Images/Sprites/Deep/Root.png",
        "/Images/Sprites/Mushroom.png",
        "/ImagesOther/a.png",
        "/b.txt"
    }));
    EXPECT_EQ(storage->list("Images"), (std::vector<std::string>{
        "/Images/Logo.png",
        "/Images/Sprites/Deep/Root.png",
        "/Images/Sprites/Mushroom.png"
    }));
    EXPECT_TRUE(storage->list("/Images/Logo.png").empty());
    EXPECT_TRUE(storage->list("/Missing").empty());
}

TEST_P(StorageModes, ListsWhatIsDirectlyInADirectory) {
    auto const storage = make();

    _Put(*storage, "/b.txt", "b");
    _Put(*storage, "/Images/Logo.png", "logo");
    _Put(*storage, "/Images/Sprites/Mushroom.png", "mushroom");
    _Put(*storage, "/Images/Sprites/Deep/Root.png", "root");

    EXPECT_EQ(storage->list("/", StorageListMode::Direct), (std::vector<std::string>{ "/Images/", "/b.txt" }));
    EXPECT_EQ(storage->list("/Images", StorageListMode::Direct), (std::vector<std::string>{ "/Images/Logo.png", "/Images/Sprites/" }));
    EXPECT_EQ(storage->list("/Images/Sprites/", StorageListMode::Direct), (std::vector<std::string>{ "/Images/Sprites/Deep/", "/Images/Sprites/Mushroom.png" }));
    EXPECT_TRUE(storage->list("/b.txt", StorageListMode::Direct).empty());
}

TEST_P(StorageModes, RemovesAFile) {
    auto const storage = make();

    _Put(*storage, "/Images/a.png", "a");
    _Put(*storage, "/Images/b.png", "b");
    storage->remove("Images/a.png");

    EXPECT_FALSE(storage->exists("/Images/a.png"));
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/Images/b.png" }));

    storage->remove("/Images/b.png");
    EXPECT_TRUE(storage->list("/", StorageListMode::Direct).empty());

    _Put(*storage, "/Images", "now a file");
    EXPECT_EQ(_Get(*storage, "/Images"), "now a file");
}

TEST_P(StorageModes, RefusesToRemoveWhatIsNotThere) {
    auto const storage = make();

    _Put(*storage, "/Images/a.png", "a");

    EXPECT_EQ(_ErrorOf([&]{ storage->remove("missing.png"); }), "Failed to remove file: File not found: /missing.png");
    EXPECT_EQ(_ErrorOf([&]{ storage->remove("/Images"); }), "Failed to remove file: File not found: /Images");
    EXPECT_TRUE(storage->exists("/Images/a.png"));
}

TEST_P(StorageModes, RemovesEverythingUnderADirectory) {
    auto const storage = make();

    _Put(*storage, "/keep.txt", "keep");
    _Put(*storage, "/Images/Logo.png", "logo");
    _Put(*storage, "/Images/Sprites/Mushroom.png", "mushroom");
    _Put(*storage, "/ImagesOther/a.png", "a");

    storage->removeAll("/Images");
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/ImagesOther/a.png", "/keep.txt" }));

    storage->removeAll("/keep.txt");
    storage->removeAll("/Missing");
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/ImagesOther/a.png", "/keep.txt" }));

    storage->removeAll("/");
    EXPECT_TRUE(storage->list("/").empty());

    _Put(*storage, "/again.txt", "again");
    EXPECT_EQ(_Get(*storage, "/again.txt"), "again");
}

TEST_P(StorageModes, RenamesAFile) {
    auto const storage = make();

    _Put(*storage, "/Levels/Street.json", "street");
    _Put(*storage, "/Levels/Yard.json", "yard");

    storage->rename("/Levels/Street.json", "/Arenas/Deep/Road.json");
    EXPECT_FALSE(storage->exists("/Levels/Street.json"));
    EXPECT_EQ(_Get(*storage, "/Arenas/Deep/Road.json"), "street");

    storage->rename("/Arenas/Deep/Road.json", "/Levels/Yard.json");
    EXPECT_EQ(_Get(*storage, "/Levels/Yard.json"), "street");
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/Levels/Yard.json" }));

    storage->rename("/Levels/Yard.json", "/Levels/Yard.json");
    EXPECT_EQ(_Get(*storage, "/Levels/Yard.json"), "street");
}

TEST_P(StorageModes, RenamesAFileToANameThatDiffersInCaseAlone) {
    auto const storage = make();

    _Put(*storage, "/hero.json", "hero");
    storage->rename("/hero.json", "/Hero.json");

    EXPECT_EQ(_Get(*storage, "/Hero.json"), "hero");
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/Hero.json" }));
}

TEST_P(StorageModes, RefusesToRenameWhatItCannot) {
    auto const storage = make();

    _Put(*storage, "/a.txt", "a");
    _Put(*storage, "/Images/b.png", "b");

    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/missing.txt", "/c.txt"); }), "Failed to rename file: File not found: /missing.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/Images", "/c.txt"); }), "Failed to rename file: File not found: /Images");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/a.txt", "/Images"); }), "Failed to rename file: Path is a directory: /Images");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/a.txt", "/"); }), "Failed to rename file: Path is a directory: /");
    EXPECT_EQ(_Get(*storage, "/a.txt"), "a");
}

TEST_P(StorageModes, RefusesToPutAFileWhereADirectoryIs) {
    auto const storage = make();

    _Put(*storage, "/Images/a.png", "a");

    EXPECT_EQ(_ErrorOf([&]{ _Put(*storage, "/Images", "x"); }), "Failed to put file: Path is a directory: /Images");
    EXPECT_EQ(_ErrorOf([&]{ _Put(*storage, "/", "x"); }), "Failed to put file: Path is a directory: /");
    EXPECT_EQ(_ErrorOf([&]{ storage->ref("/Images", _data, sizeof(_data)); }), "Failed to reference file: Path is a directory: /Images");
}

TEST_P(StorageModes, ReadsAReferencedFileLikeAnyOther) {
    auto const storage = make();

    _Put(*storage, "/Data/b.bin", "b");
    storage->ref("Data/a.bin", _data, sizeof(_data));

    EXPECT_TRUE(storage->exists("/Data/a.bin"));
    EXPECT_EQ(storage->get("/Data/a.bin"), (std::vector<std::uint8_t>{ 1, 2, 3 }));
    EXPECT_NE(storage->get("/Data/a.bin").data(), _data);
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/Data/a.bin", "/Data/b.bin" }));
    EXPECT_EQ(storage->list("/", StorageListMode::Direct), (std::vector<std::string>{ "/Data/" }));
    EXPECT_FALSE(storage->getRealPath("/Data/a.bin").has_value());
}

TEST_P(StorageModes, PutsAReferencedFileInPlaceOfAnother) {
    auto const storage = make();

    _Put(*storage, "/data.bin", "put");
    storage->ref("/data.bin", _scrambled, sizeof(_scrambled));
    storage->ref("/data.bin", _data, sizeof(_data));

    EXPECT_EQ(storage->get("/data.bin"), (std::vector<std::uint8_t>{ 1, 2, 3 }));
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/data.bin" }));
}

TEST_P(StorageModes, RefusesToChangeAReferencedFile) {
    auto const storage = make();

    _Put(*storage, "/a.txt", "a");
    storage->ref("/Data/a.bin", _data, sizeof(_data));

    EXPECT_EQ(_ErrorOf([&]{ _Put(*storage, "/Data/a.bin", "x"); }), "Failed to put file: File is referenced: /Data/a.bin");
    EXPECT_EQ(_ErrorOf([&]{ storage->remove("/Data/a.bin"); }), "Failed to remove file: File is referenced: /Data/a.bin");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/Data/a.bin", "/b.bin"); }), "Failed to rename file: File is referenced: /Data/a.bin");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/a.txt", "/Data/a.bin"); }), "Failed to rename file: File is referenced: /Data/a.bin");
    EXPECT_EQ(_ErrorOf([&]{ _Put(*storage, "/Data", "x"); }), "Failed to put file: Path is a directory: /Data");
    EXPECT_EQ(storage->get("/Data/a.bin"), (std::vector<std::uint8_t>{ 1, 2, 3 }));
    EXPECT_EQ(_Get(*storage, "/a.txt"), "a");
}

TEST_P(StorageModes, RemovesNothingWhenAReferencedFileIsUnderTheDirectory) {
    auto const storage = make();

    _Put(*storage, "/Data/b.bin", "b");
    storage->ref("/Data/Deep/a.bin", _data, sizeof(_data));

    EXPECT_EQ(_ErrorOf([&]{ storage->removeAll("/Data"); }), "Failed to remove files: File is referenced: /Data/Deep/a.bin");
    EXPECT_EQ(_ErrorOf([&]{ storage->removeAll("/"); }), "Failed to remove files: File is referenced: /Data/Deep/a.bin");
    EXPECT_EQ(_Get(*storage, "/Data/b.bin"), "b");
}

TEST_P(StorageModes, UnscramblesReferencedBytesInTheCopyItReturns) {
    auto const storage = make();

    storage->ref("/hello.txt", _scrambled, sizeof(_scrambled), 0x0123456789ABCDEFull);
    storage->ref("/raw.txt", _scrambled, sizeof(_scrambled));

    EXPECT_EQ(_Get(*storage, "/hello.txt"), "Hello, scrambled world!");
    EXPECT_EQ(storage->get("/raw.txt"), (std::vector<std::uint8_t>(_scrambled, (_scrambled + sizeof(_scrambled)))));
    EXPECT_EQ(_scrambled[0], 0xD5);
}

TEST(Storage, HasNoRealPathsInMemory) {
    auto storage = Storage();

    _Put(storage, "/a.txt", "a");

    EXPECT_FALSE(storage.getRealPath("/").has_value());
    EXPECT_FALSE(storage.getRealPath("/a.txt").has_value());
}

TEST(Storage, WritesFilesIntoItsDirectory) {
    auto const directory = _MakeDirectory("Writes");
    auto storage = Storage(directory.string());

    _Put(storage, "/Levels/Deep/Street.json", "street");
    _Put(storage, "/Levels/Deep/Street.json", "new");

    EXPECT_EQ(_ReadFile(directory / "Levels" / "Deep" / "Street.json"), "new");
    EXPECT_FALSE(std::filesystem::exists(directory / "Levels" / "Deep" / "Street.json.tmp"));
    EXPECT_EQ(storage.getRealPath("/"), directory.string());
    EXPECT_EQ(storage.getRealPath("Levels/Deep/Street.json"), (directory / "Levels" / "Deep" / "Street.json").string());
    EXPECT_EQ(storage.getRealPath("/Missing/a.txt"), (directory / "Missing" / "a.txt").string());
}

TEST(Storage, SeesWhatOtherProgramsDoToItsDirectory) {
    auto const directory = _MakeDirectory("Others");
    auto storage = Storage(directory.string());

    _WriteFile(directory / "Images" / "a.png", "a");
    std::filesystem::create_directories(directory / "Empty" / "Deeper");

    EXPECT_TRUE(storage.exists("/Images/a.png"));
    EXPECT_EQ(_Get(storage, "/Images/a.png"), "a");
    EXPECT_EQ(storage.list("/"), (std::vector<std::string>{ "/Images/a.png" }));
    EXPECT_EQ(storage.list("/", StorageListMode::Direct), (std::vector<std::string>{ "/Images/" }));

    std::filesystem::remove(directory / "Images" / "a.png");

    EXPECT_FALSE(storage.exists("/Images/a.png"));
    EXPECT_EQ(_ErrorOf([&]{ storage.get("/Images/a.png"); }), "Failed to get file: File not found: /Images/a.png");
}

TEST(Storage, DeletesFilesAndTheFoldersLeftEmptyFromDisk) {
    auto const directory = _MakeDirectory("Deletes");
    auto storage = Storage(directory.string());

    _Put(storage, "/A/B/c.txt", "c");
    _Put(storage, "/A/d.txt", "d");
    _Put(storage, "/E/F/g.txt", "g");
    _Put(storage, "/H/I/j.txt", "j");

    storage.remove("/A/B/c.txt");
    EXPECT_FALSE(std::filesystem::exists(directory / "A" / "B"));
    EXPECT_TRUE(std::filesystem::exists(directory / "A" / "d.txt"));

    storage.removeAll("/E/F");
    EXPECT_FALSE(std::filesystem::exists(directory / "E"));

    storage.rename("/H/I/j.txt", "/j.txt");
    EXPECT_FALSE(std::filesystem::exists(directory / "H"));
    EXPECT_EQ(_ReadFile(directory / "j.txt"), "j");

    storage.removeAll("/");
    EXPECT_TRUE(std::filesystem::is_directory(directory));
    EXPECT_TRUE(std::filesystem::is_empty(directory));
}

TEST(Storage, CreatesItsDirectoryWithTheFirstFile) {
    auto const directory = (_MakeDirectory("Creates") / "Not" / "There");
    auto storage = Storage(directory.string());

    EXPECT_FALSE(storage.exists("/a.txt"));
    EXPECT_TRUE(storage.list("/").empty());
    EXPECT_FALSE(std::filesystem::exists(directory));

    _Put(storage, "/a.txt", "a");
    EXPECT_EQ(_ReadFile(directory / "a.txt"), "a");
}

TEST(Storage, RefusesAFileAsItsDirectory) {
    auto const directory = _MakeDirectory("File");
    _WriteFile(directory / "a.txt", "a");

    auto const file = (directory / "a.txt").string();

    EXPECT_EQ(_ErrorOf([&]{ auto storage = Storage(file); }), "Failed to open storage: Path is a file: " + file);
}

TEST(Storage, HidesAFileOnDiskBehindAReferencedOne) {
    auto const directory = _MakeDirectory("Hides");
    auto storage = Storage(directory.string());

    _Put(storage, "/data.bin", "on disk");
    storage.ref("/data.bin", _data, sizeof(_data));

    EXPECT_EQ(storage.get("/data.bin"), (std::vector<std::uint8_t>{ 1, 2, 3 }));
    EXPECT_EQ(storage.list("/"), (std::vector<std::string>{ "/data.bin" }));
    EXPECT_EQ(_ReadFile(directory / "data.bin"), "on disk");
}

TEST(Storage, RefusesToPutAFileItCannotWrite) {
    auto const directory = _MakeDirectory("Unwritable");
    auto storage = Storage(directory.string());

    _WriteFile(directory / "a.txt", "a");

    EXPECT_EQ(_ErrorOf([&]{ _Put(storage, "/a.txt/b.txt", "b"); }), "Failed to put file: /a.txt/b.txt");
    EXPECT_EQ(_ReadFile(directory / "a.txt"), "a");
}

TEST_P(StorageModes, RefusesAPathThatLeavesIt) {
    auto const storage = make();

    _Put(*storage, "/a.txt", "a");

    EXPECT_EQ(_ErrorOf([&]{ storage->exists("/../a.txt"); }), "Failed to resolve path: Path leaves the storage: /../a.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->get("Images/../../a.txt"); }), "Failed to resolve path: Path leaves the storage: Images/../../a.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->list(".."); }), "Failed to resolve path: Path leaves the storage: ..");
    EXPECT_EQ(_ErrorOf([&]{ _Put(*storage, "/Images/../b.txt", "b"); }), "Failed to resolve path: Path leaves the storage: /Images/../b.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->ref("/../b.bin", _data, sizeof(_data)); }), "Failed to resolve path: Path leaves the storage: /../b.bin");
    EXPECT_EQ(_ErrorOf([&]{ storage->remove("/../a.txt"); }), "Failed to resolve path: Path leaves the storage: /../a.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->removeAll("/.."); }), "Failed to resolve path: Path leaves the storage: /..");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/a.txt", "/../b.txt"); }), "Failed to resolve path: Path leaves the storage: /../b.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage->rename("/../a.txt", "/b.txt"); }), "Failed to resolve path: Path leaves the storage: /../a.txt");
    EXPECT_EQ(storage->list("/"), (std::vector<std::string>{ "/a.txt" }));
}

TEST(Storage, DeletesNothingOutsideItsDirectory) {
    auto const base = _MakeDirectory("Outside");
    _WriteFile(base / "outside.txt", "outside");
    _WriteFile(base / "Root" / "inside.txt", "inside");

    auto storage = Storage((base / "Root").string());

    EXPECT_NE(_ErrorOf([&]{ storage.remove("/../outside.txt"); }), "");
    EXPECT_NE(_ErrorOf([&]{ storage.removeAll("/.."); }), "");
    EXPECT_NE(_ErrorOf([&]{ storage.rename("/../outside.txt", "/taken.txt"); }), "");
    EXPECT_NE(_ErrorOf([&]{ storage.rename("/inside.txt", "/../outside.txt"); }), "");
    EXPECT_NE(_ErrorOf([&]{ _Put(storage, "/../outside.txt", "changed"); }), "");

    EXPECT_EQ(_ReadFile(base / "outside.txt"), "outside");
    EXPECT_EQ(_ReadFile(base / "Root" / "inside.txt"), "inside");
}

TEST(Storage, KeepsItsDirectoryAndTheOnesAboveWhenItsLastFileIsRemoved) {
    auto const base = _MakeDirectory("Keeps");
    auto const root = (base / "Empty" / "Root");
    std::filesystem::create_directories(root);

    for (auto const& path : { root.string(), (root.string() + "/"), (root / "." / "Deep" / "..").string() }) {
        auto storage = Storage(path);

        _Put(storage, "/A/B/c.txt", "c");
        storage.remove("/A/B/c.txt");
        EXPECT_TRUE(std::filesystem::is_directory(root));

        _Put(storage, "/A/B/c.txt", "c");
        storage.rename("/A/B/c.txt", "/c.txt");
        storage.remove("/c.txt");
        EXPECT_TRUE(std::filesystem::is_directory(root));

        _Put(storage, "/A/B/c.txt", "c");
        storage.removeAll("/A/B");
        storage.removeAll("/");
        EXPECT_TRUE(std::filesystem::is_directory(root));
        EXPECT_TRUE(std::filesystem::is_empty(root));
    }
}

TEST(Storage, RemovesOnlyFilesWhenRemovingEverything) {
    auto const base = _MakeDirectory("OnlyFiles");
    auto const root = (base / "Root");
    auto error = std::error_code();
    _WriteFile(base / "Outside" / "kept.txt", "kept");
    _WriteFile(root / "Data" / "a.txt", "a");
    _WriteFile(root / "Data" / "Deep" / "b.txt", "b");
    std::filesystem::create_directory_symlink(base / "Outside", root / "Data" / "Link", error);

    if (error.value() != 0) {
        GTEST_SKIP() << "links cannot be made here";
    }

    auto storage = Storage(root.string());
    storage.removeAll("/Data");

    EXPECT_FALSE(std::filesystem::exists(root / "Data" / "a.txt"));
    EXPECT_FALSE(std::filesystem::exists(root / "Data" / "Deep"));
    EXPECT_TRUE(std::filesystem::is_symlink(root / "Data" / "Link"));
    EXPECT_EQ(_ReadFile(base / "Outside" / "kept.txt"), "kept");
}

TEST(Storage, RefusesToChangeWhatALinkLeadsTo) {
    auto const base = _MakeDirectory("Links");
    auto const root = (base / "Root");
    auto error = std::error_code();
    _WriteFile(base / "Outside" / "a.txt", "outside");
    _WriteFile(root / "inside.txt", "inside");
    std::filesystem::create_directory_symlink(base / "Outside", root / "Link", error);

    if (error.value() != 0) {
        GTEST_SKIP() << "links cannot be made here";
    }

    auto storage = Storage(root.string());

    EXPECT_EQ(_Get(storage, "/Link/a.txt"), "outside");
    EXPECT_EQ(_ErrorOf([&]{ storage.remove("/Link/a.txt"); }), "Failed to resolve path: Path leaves the storage: /Link/a.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage.removeAll("/Link"); }), "Failed to resolve path: Path leaves the storage: /Link");
    EXPECT_EQ(_ErrorOf([&]{ _Put(storage, "/Link/a.txt", "changed"); }), "Failed to resolve path: Path leaves the storage: /Link/a.txt");
    EXPECT_EQ(_ErrorOf([&]{ _Put(storage, "/Link/b.txt", "new"); }), "Failed to resolve path: Path leaves the storage: /Link/b.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage.rename("/Link/a.txt", "/moved.txt"); }), "Failed to resolve path: Path leaves the storage: /Link/a.txt");
    EXPECT_EQ(_ErrorOf([&]{ storage.rename("/inside.txt", "/Link/a.txt"); }), "Failed to resolve path: Path leaves the storage: /Link/a.txt");

    storage.removeAll("/");

    EXPECT_EQ(_ReadFile(base / "Outside" / "a.txt"), "outside");
    EXPECT_FALSE(std::filesystem::exists(base / "Outside" / "b.txt"));
    EXPECT_FALSE(std::filesystem::exists(root / "inside.txt"));
    EXPECT_TRUE(std::filesystem::is_symlink(root / "Link"));
}

TEST(Storage, LeavesAFileNamedLikeItsTemporaryOneAlone) {
    auto const directory = _MakeDirectory("Temporary");
    auto storage = Storage(directory.string());

    _WriteFile(directory / "a.txt.tmp", "kept");
    _Put(storage, "/a.txt", "a");

    EXPECT_EQ(_ReadFile(directory / "a.txt"), "a");
    EXPECT_EQ(_ReadFile(directory / "a.txt.tmp"), "kept");
    EXPECT_EQ(storage.list("/"), (std::vector<std::string>{ "/a.txt", "/a.txt.tmp" }));
}

TEST(Storage, RefusesTheRootOfAFileSystemAsItsDirectory) {
    auto const root = std::filesystem::temp_directory_path().root_path().string();

    EXPECT_EQ(_ErrorOf([&]{ auto storage = Storage(root); }), "Failed to open storage: Path is the root of a file system: " + root);
    EXPECT_EQ(_ErrorOf([&]{ auto storage = Storage(""); }), "Failed to open storage: Path is empty");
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
