/*
 * Copyright (c) 2026 Roman Kirsanov
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <Rocket/Base/Profile.hpp>
#include <Rocket/Base/Bundle.hpp>

namespace Rocket {

static std::string _NormalizePath(std::string const& path) {
    PROFILE

    auto result = std::string();
    auto start = std::size_t(0);

    while (start <= path.size()) {
        auto end = path.find('/', start);

        if (end == std::string::npos) {
            end = path.size();
        }

        auto const segment = path.substr(start, (end - start));

        if (segment.empty() == false && segment != ".") {
            result += "/" + segment;
        }

        start = (end + 1);
    }

    return (result.empty() ? "/" : result);
}

Bundle::Bundle() :
    _files() {
}

bool Bundle::exists(std::string const& path) const {
    PROFILE

    return (isFile(path) || isDirectory(path));
}

bool Bundle::isFile(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    for (auto const& file : _files) {
        auto const mountPath = file.match(
            [](auto const& item) -> std::string const& {
                return item.mountPath;
            }
        );

        if (mountPath == normalized) {
            return true;
        }
    }

    return false;
}

bool Bundle::isDirectory(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);
    auto const prefix = (normalized + "/");

    if (normalized == "/") {
        return true;
    }

    for (auto const& file : _files) {
        auto const mountPath = file.match(
            [](auto const& item) -> std::string const& {
                return item.mountPath;
            }
        );

        if (mountPath.starts_with(prefix)) {
            return true;
        }
    }

    return false;
}

std::vector<std::uint8_t> Bundle::readFile(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    for (auto it = _files.rbegin(); it != _files.rend(); ++it) {
        if (auto const virtualFile = it->as<_VirtualFile>(); virtualFile != nullptr && virtualFile->mountPath == normalized) {
            return std::vector<std::uint8_t>(virtualFile->data, (virtualFile->data + virtualFile->size));
        }

        if (auto const realFile = it->as<_RealFile>(); realFile != nullptr && realFile->mountPath == normalized) {
            auto error = std::error_code();
            auto const size = std::filesystem::file_size(realFile->realPath, error);

            if (error.value() != 0) {
                throw std::runtime_error(std::format("Failed to read file: {}", normalized));
            }

            auto file = std::ifstream(realFile->realPath, std::ios::binary);
            auto result = std::vector<std::uint8_t>(size);

            if (file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size())).fail()) {
                throw std::runtime_error(std::format("Failed to read file: {}", normalized));
            }

            return result;
        }
    }

    throw std::runtime_error(std::format("Failed to read file: File not found: {}", normalized));
}

std::vector<std::string> Bundle::list(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);
    auto const prefix = (normalized == "/" ? normalized : (normalized + "/"));
    auto result = std::vector<std::string>();

    for (auto const& file : _files) {
        auto const mountPath = file.match(
            [](auto const& item) -> std::string const& {
                return item.mountPath;
            }
        );

        if (mountPath.starts_with(prefix)) {
            result.push_back(
                mountPath.substr(0, mountPath.find('/', prefix.size()))
            );
        }
    }

    std::sort(result.begin(), result.end());

    result.erase(std::unique(result.begin(), result.end()), result.end());

    return result;
}

std::vector<std::string> Bundle::tree(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);
    auto const prefix = (normalized == "/" ? normalized : (normalized + "/"));
    auto result = std::vector<std::string>();

    for (auto const& file : _files) {
        auto const mountPath = file.match(
            [](auto const& item) -> std::string const& {
                return item.mountPath;
            }
        );

        if (mountPath.starts_with(prefix)) {
            result.push_back(mountPath);
        }
    }

    std::sort(result.begin(), result.end());

    result.erase(std::unique(result.begin(), result.end()), result.end());

    return result;
}

void Bundle::mountDirectory(std::string const& path, std::string const& mountPath) {
    PROFILE

    if (std::filesystem::is_directory(path) == false) {
        throw std::runtime_error(std::format("Failed to mount directory: {}", path));
    }

    auto const root = _NormalizePath(mountPath);

    for (auto const& entry : std::filesystem::recursive_directory_iterator(path)) {
        if (entry.is_regular_file()) {
            _files.push_back(
                _RealFile{
                    .mountPath = _NormalizePath(
                        root + "/" + std::filesystem::relative(entry.path(), path).generic_string()
                    ),
                    .realPath = entry.path().string()
                }
            );
        }
    }
}

void Bundle::mountFile(std::string const& path, std::string const& mountPath) {
    PROFILE

    if (std::filesystem::is_regular_file(path) == false) {
        throw std::runtime_error(std::format("Failed to mount file: {}", path));
    }

    _files.push_back(
        _RealFile{
            .mountPath = _NormalizePath(mountPath),
            .realPath = path
        }
    );
}

void Bundle::mountData(std::uint8_t const* data, std::size_t size, std::string const& mountPath) {
    PROFILE

    _files.push_back(
        _VirtualFile{
            .mountPath = _NormalizePath(mountPath),
            .data = data,
            .size = size
        }
    );
}

void Bundle::unmountFile(std::string const& mountPath) {
    PROFILE

    auto const normalized = _NormalizePath(mountPath);

    for (auto it = _files.rbegin(); it != _files.rend(); ++it) {
        auto const& path = it->match(
            [](auto const& item) -> std::string const& {
                return item.mountPath;
            }
        );

        if (path == normalized) {
            _files.erase(std::next(it).base());
            return;
        }
    }

    throw std::runtime_error(std::format("Failed to unmount file: {}", normalized));
}

} /* namespace Rocket */
