/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <Rocket/Base/Enum.hpp>

namespace Rocket {

/**
 * A read-only bundle of program resources: a single tree of normalized paths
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
     * Reads a file into a new buffer the caller owns. Mounted data is copied,
     * so every file reads the same way wherever it comes from. An empty file
     * reads as an empty vector.
     *
     * When several files are mounted at path, the one mounted last is read.
     *
     * @throws std::runtime_error When no file is mounted at path, or the file
     *         on disk cannot be read.
     */
    std::vector<std::uint8_t> readFile(std::string const& path) const;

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
     * @param data      Bytes; must outlive the bundle.
     * @param size      Number of bytes.
     * @param mountPath Path of the file in the bundle.
     */
    void mountData(std::uint8_t const* data, std::size_t size, std::string const& mountPath);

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
    };

    struct _RealFile {
        std::string mountPath;
        std::string realPath;
    };

    using _File = Enum<_VirtualFile, _RealFile>;

    std::vector<_File> _files;
};

} /* namespace Rocket */