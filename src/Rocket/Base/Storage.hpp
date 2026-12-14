/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Rocket {

/** How deep Storage::list goes. */
enum class StorageListMode {
    /** Every file under the directory, at any depth. */
    All,
    /** Only the files and directories directly inside the directory. */
    Direct
};

/**
 * A store of files under normalized paths ("/a/b.png") that reads and writes
 * the same way whether the files are kept in memory or on disk.
 *
 * A storage is one or the other for its whole life. Made without a path, it
 * keeps every file in memory for as long as it lives. Made with the path of a
 * directory, it is that directory: "/" is the directory itself, and every
 * file is read from disk and written to disk.
 *
 * Either kind can also hold referenced files: bytes that live outside the
 * storage, such as data built into the program, shown at a path by ref. They
 * are read like any other file, are never copied or written anywhere, and
 * cannot be changed through the storage. In a storage on disk a referenced
 * file hides a file on disk at the same path.
 *
 * Directories are not kept on their own: a path is a directory while a file
 * is somewhere under it, and stops being one with the last of them. A folder
 * on disk with no file anywhere under it is therefore not seen.
 *
 * A path cannot have ".." in it: every function throws std::runtime_error for
 * one. A storage on disk changes nothing outside its directory: it also
 * throws when asked to put, remove or rename a file that a link inside the
 * directory leads out to, though it reads such a file.
 *
 * Paths in memory are told apart exactly as written; paths on disk follow the
 * file system, which may ignore case.
 */
class Storage {
public:
    Storage(Storage&&) = delete;
    Storage(Storage const&) = delete;
    Storage& operator=(Storage&&) = delete;
    Storage& operator=(Storage const&) = delete;

    /** Constructs a storage in memory, with no files. */
    Storage();

    /**
     * Constructs a storage on disk. The directory does not have to be there
     * yet: it is created by the first put, and until then the storage has no
     * files.
     *
     * @throws std::runtime_error When path is empty, is a file, or is the root
     *         of a file system.
     *
     * @param path Directory on disk the storage reads and writes.
     */
    Storage(std::string const& path);

    /**
     * Whether a file is at path, referenced files included. A directory is not
     * a file: to ask about one, list it.
     */
    bool exists(std::string const& path) const;

    /**
     * The full paths of the files under a directory, referenced files
     * included, sorted; empty when path is not a directory.
     *
     * StorageListMode::All lists every file at any depth
     * ("/Images/Sprites/Mushroom.png") and no directories.
     *
     * StorageListMode::Direct lists only what is directly inside the
     * directory: a file by its path ("/Images/Logo.png"), a directory by its
     * path with a slash at the end ("/Images/Sprites/"), so the two are told
     * apart without asking about each.
     *
     * A storage on disk reads the directory as it is now, so files put there
     * by other programs are listed too.
     *
     * @param path Directory to list.
     * @param mode How deep to list; everything by default.
     */
    std::vector<std::string> list(std::string const& path, StorageListMode mode = StorageListMode::All) const;

    /**
     * Reads a file into a new buffer the caller owns. An empty file reads as
     * an empty vector. Referenced bytes are copied, and unscrambled in the
     * copy when they were referenced with a key.
     *
     * @throws std::runtime_error When there is no file at path, or the file on
     *         disk cannot be read.
     */
    std::vector<std::uint8_t> get(std::string const& path) const;

    /**
     * Creates a file, or replaces the contents of the one at path.
     *
     * A storage on disk writes the file to disk. Folders missing on the way
     * are created, and a file already there is replaced as a whole, so it is
     * never left half written.
     *
     * A storage in memory keeps its own copy of the bytes.
     *
     * @throws std::runtime_error When path is a directory or a referenced
     *         file, or the file on disk cannot be written.
     *
     * @param path Path of the file in the storage.
     * @param data New contents of the file.
     */
    void put(std::string const& path, std::vector<std::uint8_t> const& data);

    /**
     * Shows bytes that live outside the storage as the file at path, without
     * copying them. The file is read-only: put, remove and rename throw for
     * it. It takes the place of a file already at path: a storage in memory
     * forgets that file, a storage on disk leaves it on disk, unseen.
     * Referencing a path again replaces the reference.
     *
     * Bytes scrambled with ScrambleData are unscrambled by get, in the copy it
     * returns; the referenced bytes stay scrambled.
     *
     * @throws std::runtime_error When path is a directory.
     *
     * @param path          Path of the file in the storage.
     * @param data          Bytes; must outlive the storage.
     * @param size          Number of bytes.
     * @param unscrambleKey Key the bytes were scrambled with; nothing when they
     *                      are not scrambled.
     */
    void ref(std::string const& path, std::uint8_t const* data, std::size_t size, std::optional<std::uint64_t> const& unscrambleKey = std::nullopt);

    /**
     * Removes a file. A storage on disk deletes it from disk; a storage in
     * memory forgets it.
     *
     * @throws std::runtime_error When there is no file at path, when it is a
     *         referenced file, or the file on disk cannot be deleted.
     */
    void remove(std::string const& path);

    /**
     * Removes every file under a directory, at any depth, so that path no
     * longer exists. On disk only files are deleted, and then the folders that
     * are left empty, up to but not including the directory of the storage
     * itself; anything else in a folder, such as a link to another folder,
     * stays with the folder that holds it. Does nothing when path is not a
     * directory.
     *
     * @throws std::runtime_error When a referenced file is under path, before
     *         anything is removed, or when a file on disk cannot be deleted.
     */
    void removeAll(std::string const& path);

    /**
     * Renames a file to another path, replacing a file already there. On disk
     * the file itself is renamed, so a name can change in case alone.
     *
     * @throws std::runtime_error When there is no file at from, when to is a
     *         directory, when either is a referenced file, or the file on disk
     *         cannot be renamed.
     *
     * @param from Path of the file to rename.
     * @param to   Path the file is renamed to.
     */
    void rename(std::string const& from, std::string const& to);

    /**
     * The path on disk that path stands for, whether or not anything is there:
     * the directory of the storage for "/". Nothing for a storage in memory,
     * and nothing for a referenced file.
     */
    std::optional<std::string> getRealPath(std::string const& path) const;
private:
    struct _Ref {
        std::string path;
        std::uint8_t const* data;
        std::size_t size;
        std::optional<std::uint64_t> unscrambleKey;
    };

    struct _File {
        std::string path;
        std::vector<std::uint8_t> data;
    };

    std::optional<std::string> _directory;
    std::vector<_File> _files;
    std::vector<_Ref> _refs;

    bool _existsRef(std::string const&) const;
    bool _existsDisk(std::string const&) const;
    bool _existsMemory(std::string const&) const;
    bool _isDirectoryRef(std::string const&) const;
    bool _isDirectoryDisk(std::string const&) const;
    bool _isDirectoryMemory(std::string const&) const;
    std::vector<std::uint8_t> _getRef(std::string const&) const;
    std::vector<std::uint8_t> _getDisk(std::string const&) const;
    std::vector<std::uint8_t> _getMemory(std::string const&) const;
    void _listRef(std::vector<std::string>&, std::string const&, StorageListMode) const;
    void _listDisk(std::vector<std::string>&, std::string const&, StorageListMode) const;
    void _listMemory(std::vector<std::string>&, std::string const&, StorageListMode) const;
    void _putDisk(std::string const&, std::vector<std::uint8_t> const&);
    void _putMemory(std::string const&, std::vector<std::uint8_t> const&);
    void _removeDisk(std::string const&);
    void _removeMemory(std::string const&);
    void _removeAllDisk(std::string const&);
    void _removeAllMemory(std::string const&);
    void _renameDisk(std::string const&, std::string const&);
    void _renameMemory(std::string const&, std::string const&);
};

/**
 * Scrambles bytes in place by XOR with a SplitMix64 keystream seeded by the key: state
 * starts at the key; for each 8 bytes, state += 0x9E3779B97F4A7C15, z = state,
 * z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9,
 * z = (z ^ (z >> 27)) * 0x94D049BB133111EB, z ^= (z >> 31), and the 8 bytes of
 * z, least significant first, are XORed with the next 8 bytes of data (fewer
 * for the last ones). Arithmetic wraps at 64 bits. Makes embedded assets
 * harder to extract; it is not encryption.
 *
 * @param data Bytes to scramble in place.
 * @param key  Key seeding the keystream.
 */
void ScrambleData(std::vector<std::uint8_t>& data, std::uint64_t key);

/**
 * Unscrambles, in place, bytes scrambled by ScrambleData with the same key.
 *
 * @param data Scrambled bytes to unscramble in place.
 * @param key  Key the bytes were scrambled with.
 */
void UnscrambleData(std::vector<std::uint8_t>& data, std::uint64_t key);

} /* namespace Rocket */
