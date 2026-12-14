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

static void _ApplyKeystream(std::vector<std::uint8_t>& data, std::uint64_t key) {
    PROFILE

    auto state = key;

    for (auto offset = std::size_t(0); offset < data.size(); offset += 8) {
        state += 0x9E3779B97F4A7C15ull;

        auto z = state;
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull);
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EBull);
        z ^= (z >> 31);

        for (auto index = std::size_t(0); index < 8 && (offset + index) < data.size(); index++) {
            data[offset + index] ^= static_cast<std::uint8_t>(z >> (index * 8));
        }
    }
}

Bundle::Bundle() :
    _files() {
}

bool Bundle::exists(std::string const& path) const {
    PROFILE

    return isFile(path) || isDirectory(path);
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

std::vector<std::uint8_t> Bundle::readAll(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    for (auto it = _files.rbegin(); it != _files.rend(); ++it) {
        if (auto const virtualFile = it->as<_VirtualFile>(); virtualFile != nullptr && virtualFile->mountPath == normalized) {
            if (virtualFile->written.has_value()) {
                return virtualFile->written.value();
            }

            auto result = std::vector<std::uint8_t>(virtualFile->data, (virtualFile->data + virtualFile->size));

            if (virtualFile->unscrambleKey.has_value()) {
                UnscrambleData(result, virtualFile->unscrambleKey.value());
            }

            return result;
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

void Bundle::writeAll(std::string const& path, std::vector<std::uint8_t> const& data) {
    PROFILE

    auto const normalized = _NormalizePath(path);

    for (auto it = _files.rbegin(); it != _files.rend(); ++it) {
        if (auto const virtualFile = it->as<_VirtualFile>(); virtualFile != nullptr && virtualFile->mountPath == normalized) {
            virtualFile->written = data;
            return;
        }

        if (auto const realFile = it->as<_RealFile>(); realFile != nullptr && realFile->mountPath == normalized) {
            auto file = std::ofstream(realFile->realPath, (std::ios::binary | std::ios::trunc));

            file.write(reinterpret_cast<char const*>(data.data()), static_cast<std::streamsize>(data.size()));
            file.flush();

            if (file.fail()) {
                throw std::runtime_error(std::format("Failed to write file: {}", normalized));
            }

            return;
        }
    }

    throw std::runtime_error(std::format("Failed to write file: File not found: {}", normalized));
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

void Bundle::mountData(
    std::uint8_t const* data,
    std::size_t size,
    std::string const& mountPath,
    std::optional<std::uint64_t> const& unscrambleKey
) {
    PROFILE

    _files.push_back(
        _VirtualFile{
            .mountPath = _NormalizePath(mountPath),
            .data = data,
            .size = size,
            .unscrambleKey = unscrambleKey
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

void ScrambleData(std::vector<std::uint8_t>& data, std::uint64_t key) {
    PROFILE

    _ApplyKeystream(data, key);
}

void UnscrambleData(std::vector<std::uint8_t>& data, std::uint64_t key) {
    PROFILE

    _ApplyKeystream(data, key);
}

} /* namespace Rocket */
