/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <Rocket/Base/Enum.hpp>

namespace Rocket {

/**
 * A bundle of program resources: a single tree of normalized paths
 * ("/a/b.png") assembled from mounted directories, files and in-memory data.
 * When mounts overlap, the one mounted last wins.
 */
class Bundle {
public:
    Bundle();
    Bundle(Bundle const&) = delete;
    Bundle(Bundle&&) = delete;
    Bundle& operator=(Bundle const&) = delete;
    Bundle& operator=(Bundle&&) = delete;

    bool exists(std::string const& path) const;
    bool isFile(std::string const& path) const;
    bool isDirectory(std::string const& path) const;

    /**
     * The full paths of the files and directories directly inside a directory
     * ("/Images/Sprites"), merged across mounts and sorted; empty when path is
     * not a directory.
     */
    std::vector<std::string> list(std::string const& path) const;

    /**
     * The full paths of every file under a directory, at any depth
     * ("/Images/Sprites/Mushroom.png"), merged across mounts and sorted; empty
     * when path is not a directory.
     */
    std::vector<std::string> tree(std::string const& path) const;

    /**
     * Reads a file into a new buffer the caller owns. Mounted data is copied,
     * so every file reads the same way wherever it comes from. An empty file
     * reads as an empty vector.
     *
     * When several files are mounted at path, the one mounted last is read.
     *
     * @throws std::runtime_error When no file is mounted at path, or the file
     *         on disk cannot be read.
     */
    std::vector<std::uint8_t> readAll(std::string const& path) const;

    /**
     * Replaces the contents of a mounted file. A file on disk is rewritten on
     * disk. Mounted data is left untouched: the bundle keeps its own copy of
     * the new bytes, as they are, for as long as the file stays mounted, and
     * reads that copy from then on.
     *
     * When several files are mounted at path, the one mounted last is written.
     *
     * @throws std::runtime_error When no file is mounted at path, or the file
     *         on disk cannot be written.
     *
     * @param path Path of the file in the bundle.
     * @param data New contents of the file.
     */
    void writeAll(std::string const& path, std::vector<std::uint8_t> const& data);

    /**
     * Mounts every file under a directory on disk, scanned once now; files
     * added to the directory later do not appear.
     *
     * @throws std::runtime_error When path is not a directory.
     *
     * @param path      Directory on disk.
     * @param mountPath Where its contents appear in the bundle.
     */
    void mountDirectory(std::string const& path, std::string const& mountPath);

    /**
     * Mounts a single file on disk.
     *
     * @throws std::runtime_error When path is not a file.
     *
     * @param path      File on disk.
     * @param mountPath Path of the file in the bundle.
     */
    void mountFile(std::string const& path, std::string const& mountPath);

    /**
     * Mounts bytes in memory without copying them.
     *
     * Bytes scrambled with ScrambleData are unscrambled by readAll, in the
     * copy it returns; the mounted bytes stay scrambled.
     *
     * @param data          Bytes; must outlive the bundle.
     * @param size          Number of bytes.
     * @param mountPath     Path of the file in the bundle.
     * @param unscrambleKey Key the bytes were scrambled with; nothing when they
     *                      are not scrambled.
     */
    void mountData(
        std::uint8_t const* data,
        std::size_t size,
        std::string const& mountPath,
        std::optional<std::uint64_t> const& unscrambleKey = std::nullopt
    );

    /**
     * Removes the file mounted last at mountPath, so one mounted there before
     * it shows again.
     *
     * @throws std::runtime_error When no file is mounted at mountPath.
     */
    void unmountFile(std::string const& mountPath);
private:
    struct _VirtualFile {
        std::string mountPath;
        std::uint8_t const* data;
        std::size_t size;
        std::optional<std::uint64_t> unscrambleKey;
        std::optional<std::vector<std::uint8_t>> written;
    };

    struct _RealFile {
        std::string mountPath;
        std::string realPath;
    };

    using _File = Enum<_VirtualFile, _RealFile>;

    std::vector<_File> _files;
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