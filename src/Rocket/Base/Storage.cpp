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
#include <system_error>
#include <vector>
#include <Rocket/Base/Profile.hpp>
#include <Rocket/Base/Storage.hpp>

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

static std::string _GetPrefix(std::string const& path) {
    PROFILE

    return (path == "/" ? path : (path + "/"));
}

static std::filesystem::path _GetDiskPath(std::string const& directory, std::string const& path) {
    PROFILE

    return (path == "/" ? std::filesystem::path(directory) : (std::filesystem::path(directory) / path.substr(1)));
}

static void _AppendListed(std::vector<std::string>& result, std::string const& file, std::string const& prefix, StorageListMode mode) {
    PROFILE

    if (file.starts_with(prefix) == false) {
        return;
    }

    auto const end = file.find('/', prefix.size());

    if (mode == StorageListMode::All || end == std::string::npos) {
        result.push_back(file);
    } else {
        result.push_back(file.substr(0, (end + 1)));
    }
}

static bool _HasFileUnder(std::filesystem::path const& folder) {
    PROFILE

    for (auto const& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (entry.is_regular_file()) {
            return true;
        }
    }

    return false;
}

static void _RemoveEmptyFolders(std::filesystem::path folder, std::filesystem::path const& root) {
    PROFILE

    auto error = std::error_code();

    while (folder != root && std::filesystem::is_empty(folder, error)) {
        std::filesystem::remove(folder, error);
        folder = folder.parent_path();
    }
}

Storage::Storage()
    : _directory()
    , _files()
    , _refs() {}

Storage::Storage(std::string const& path)
    : _directory(path)
    , _files()
    , _refs()
{
    PROFILE

    if (std::filesystem::exists(path) && std::filesystem::is_directory(path) == false) {
        throw std::runtime_error(std::format("Failed to open storage: Path is a file: {}", path));
    }
}

bool Storage::exists(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    return (_existsRef(normalized) || (_directory.has_value() ? _existsDisk(normalized) : _existsMemory(normalized)));
}

std::vector<std::string> Storage::list(std::string const& path, StorageListMode mode) const {
    PROFILE

    auto const normalized = _NormalizePath(path);
    auto result = std::vector<std::string>();

    _listRef(result, normalized, mode);

    if (_directory.has_value()) {
        _listDisk(result, normalized, mode);
    } else {
        _listMemory(result, normalized, mode);
    }

    std::sort(result.begin(), result.end());

    result.erase(std::unique(result.begin(), result.end()), result.end());

    return result;
}

std::vector<std::uint8_t> Storage::get(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    if (_existsRef(normalized)) {
        return _getRef(normalized);
    }

    return (_directory.has_value() ? _getDisk(normalized) : _getMemory(normalized));
}

void Storage::put(std::string const& path, std::vector<std::uint8_t> const& data) {
    PROFILE

    auto const normalized = _NormalizePath(path);

    if (_existsRef(normalized)) {
        throw std::runtime_error(std::format("Failed to put file: File is referenced: {}", normalized));
    }

    if (_isDirectoryRef(normalized) || (_directory.has_value() ? _isDirectoryDisk(normalized) : _isDirectoryMemory(normalized))) {
        throw std::runtime_error(std::format("Failed to put file: Path is a directory: {}", normalized));
    }

    if (_directory.has_value()) {
        _putDisk(normalized, data);
    } else {
        _putMemory(normalized, data);
    }
}

void Storage::ref(std::string const& path, std::uint8_t const* data, std::size_t size, std::optional<std::uint64_t> const& unscrambleKey) {
    PROFILE

    auto const normalized = _NormalizePath(path);

    if (_isDirectoryRef(normalized) || (_directory.has_value() ? _isDirectoryDisk(normalized) : _isDirectoryMemory(normalized))) {
        throw std::runtime_error(std::format("Failed to reference file: Path is a directory: {}", normalized));
    }

    if (auto const found = std::ranges::find(_refs, normalized, &_Ref::path); found != _refs.end()) {
        _refs.erase(found);
    }

    if (auto const found = std::ranges::find(_files, normalized, &_File::path); found != _files.end()) {
        _files.erase(found);
    }

    _refs.push_back(
        _Ref{
            .path = normalized,
            .data = data,
            .size = size,
            .unscrambleKey = unscrambleKey
        }
    );
}

void Storage::remove(std::string const& path) {
    PROFILE

    auto const normalized = _NormalizePath(path);

    if (_existsRef(normalized)) {
        throw std::runtime_error(std::format("Failed to remove file: File is referenced: {}", normalized));
    }

    if (_directory.has_value()) {
        _removeDisk(normalized);
    } else {
        _removeMemory(normalized);
    }
}

void Storage::removeAll(std::string const& path) {
    PROFILE

    auto const normalized = _NormalizePath(path);
    auto const prefix = _GetPrefix(normalized);

    for (auto const& ref : _refs) {
        if (ref.path.starts_with(prefix)) {
            throw std::runtime_error(std::format("Failed to remove files: File is referenced: {}", ref.path));
        }
    }

    if (_directory.has_value()) {
        _removeAllDisk(normalized);
    } else {
        _removeAllMemory(normalized);
    }
}

void Storage::rename(std::string const& from, std::string const& to) {
    PROFILE

    auto const source = _NormalizePath(from);
    auto const target = _NormalizePath(to);

    if (_existsRef(source)) {
        throw std::runtime_error(std::format("Failed to rename file: File is referenced: {}", source));
    }

    if (_existsRef(target)) {
        throw std::runtime_error(std::format("Failed to rename file: File is referenced: {}", target));
    }

    if ((_directory.has_value() ? _existsDisk(source) : _existsMemory(source)) == false) {
        throw std::runtime_error(std::format("Failed to rename file: File not found: {}", source));
    }

    if (_isDirectoryRef(target) || (_directory.has_value() ? _isDirectoryDisk(target) : _isDirectoryMemory(target))) {
        throw std::runtime_error(std::format("Failed to rename file: Path is a directory: {}", target));
    }

    if (source == target) {
        return;
    }

    if (_directory.has_value()) {
        _renameDisk(source, target);
    } else {
        _renameMemory(source, target);
    }
}

std::optional<std::string> Storage::getRealPath(std::string const& path) const {
    PROFILE

    auto const normalized = _NormalizePath(path);

    if (_directory.has_value() == false || _existsRef(normalized)) {
        return std::nullopt;
    }

    return _GetDiskPath(_directory.value(), normalized).string();
}

bool Storage::_existsRef(std::string const& path) const {
    PROFILE

    return std::ranges::contains(_refs, path, &_Ref::path);
}

bool Storage::_existsDisk(std::string const& path) const {
    PROFILE

    return std::filesystem::is_regular_file(_GetDiskPath(_directory.value(), path));
}

bool Storage::_existsMemory(std::string const& path) const {
    PROFILE

    return std::ranges::contains(_files, path, &_File::path);
}

bool Storage::_isDirectoryRef(std::string const& path) const {
    PROFILE

    auto const prefix = _GetPrefix(path);

    for (auto const& ref : _refs) {
        if (ref.path.starts_with(prefix)) {
            return true;
        }
    }

    return false;
}

bool Storage::_isDirectoryDisk(std::string const& path) const {
    PROFILE

    return (path == "/" || std::filesystem::is_directory(_GetDiskPath(_directory.value(), path)));
}

bool Storage::_isDirectoryMemory(std::string const& path) const {
    PROFILE

    auto const prefix = _GetPrefix(path);

    if (path == "/") {
        return true;
    }

    for (auto const& file : _files) {
        if (file.path.starts_with(prefix)) {
            return true;
        }
    }

    return false;
}

std::vector<std::uint8_t> Storage::_getRef(std::string const& path) const {
    PROFILE

    auto const ref = std::ranges::find(_refs, path, &_Ref::path);
    auto result = std::vector<std::uint8_t>(ref->data, (ref->data + ref->size));

    if (ref->unscrambleKey.has_value()) {
        UnscrambleData(result, ref->unscrambleKey.value());
    }

    return result;
}

std::vector<std::uint8_t> Storage::_getDisk(std::string const& path) const {
    PROFILE

    auto const source = _GetDiskPath(_directory.value(), path);
    auto error = std::error_code();

    if (std::filesystem::is_regular_file(source) == false) {
        throw std::runtime_error(std::format("Failed to get file: File not found: {}", path));
    }

    auto const size = std::filesystem::file_size(source, error);

    if (error.value() != 0) {
        throw std::runtime_error(std::format("Failed to get file: {}", path));
    }

    auto file = std::ifstream(source, std::ios::binary);
    auto result = std::vector<std::uint8_t>(size);

    if (file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size())).fail()) {
        throw std::runtime_error(std::format("Failed to get file: {}", path));
    }

    return result;
}

std::vector<std::uint8_t> Storage::_getMemory(std::string const& path) const {
    PROFILE

    auto const file = std::ranges::find(_files, path, &_File::path);

    if (file == _files.end()) {
        throw std::runtime_error(std::format("Failed to get file: File not found: {}", path));
    }

    return file->data;
}

void Storage::_listRef(std::vector<std::string>& result, std::string const& path, StorageListMode mode) const {
    PROFILE

    auto const prefix = _GetPrefix(path);

    for (auto const& ref : _refs) {
        _AppendListed(result, ref.path, prefix, mode);
    }
}

void Storage::_listDisk(std::vector<std::string>& result, std::string const& path, StorageListMode mode) const {
    PROFILE

    auto const folder = _GetDiskPath(_directory.value(), path);
    auto const prefix = _GetPrefix(path);

    if (std::filesystem::is_directory(folder) == false) {
        return;
    }

    if (mode == StorageListMode::All) {
        for (auto const& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (entry.is_regular_file()) {
                result.push_back(prefix + entry.path().lexically_relative(folder).generic_string());
            }
        }
    } else {
        for (auto const& entry : std::filesystem::directory_iterator(folder)) {
            if (entry.is_regular_file()) {
                result.push_back(prefix + entry.path().filename().generic_string());
            } else if (entry.is_directory() && _HasFileUnder(entry.path())) {
                result.push_back(prefix + entry.path().filename().generic_string() + "/");
            }
        }
    }
}

void Storage::_listMemory(std::vector<std::string>& result, std::string const& path, StorageListMode mode) const {
    PROFILE

    auto const prefix = _GetPrefix(path);

    for (auto const& file : _files) {
        _AppendListed(result, file.path, prefix, mode);
    }
}

void Storage::_putDisk(std::string const& path, std::vector<std::uint8_t> const& data) {
    PROFILE

    auto const target = _GetDiskPath(_directory.value(), path);
    auto const temporary = std::filesystem::path(target.string() + ".tmp");
    auto error = std::error_code();

    std::filesystem::create_directories(target.parent_path(), error);

    auto file = std::ofstream(temporary, (std::ios::binary | std::ios::trunc));

    file.write(reinterpret_cast<char const*>(data.data()), static_cast<std::streamsize>(data.size()));
    file.close();

    if (file.fail()) {
        std::filesystem::remove(temporary, error);
        throw std::runtime_error(std::format("Failed to put file: {}", path));
    }

    std::filesystem::rename(temporary, target, error);

    if (error.value() != 0) {
        std::filesystem::remove(temporary, error);
        throw std::runtime_error(std::format("Failed to put file: {}", path));
    }
}

void Storage::_putMemory(std::string const& path, std::vector<std::uint8_t> const& data) {
    PROFILE

    if (auto const file = std::ranges::find(_files, path, &_File::path); file != _files.end()) {
        file->data = data;
    } else {
        _files.push_back(_File{ .path = path, .data = data });
    }
}

void Storage::_removeDisk(std::string const& path) {
    PROFILE

    auto const target = _GetDiskPath(_directory.value(), path);
    auto error = std::error_code();

    if (std::filesystem::is_regular_file(target) == false) {
        throw std::runtime_error(std::format("Failed to remove file: File not found: {}", path));
    }

    if (std::filesystem::remove(target, error) == false) {
        throw std::runtime_error(std::format("Failed to remove file: {}", path));
    }

    _RemoveEmptyFolders(target.parent_path(), _directory.value());
}

void Storage::_removeMemory(std::string const& path) {
    PROFILE

    auto const file = std::ranges::find(_files, path, &_File::path);

    if (file == _files.end()) {
        throw std::runtime_error(std::format("Failed to remove file: File not found: {}", path));
    }

    _files.erase(file);
}

void Storage::_removeAllDisk(std::string const& path) {
    PROFILE

    auto const folder = _GetDiskPath(_directory.value(), path);
    auto targets = std::vector<std::filesystem::path>();
    auto error = std::error_code();

    if (std::filesystem::is_directory(folder) == false) {
        return;
    }

    if (path == "/") {
        for (auto const& entry : std::filesystem::directory_iterator(folder)) {
            targets.push_back(entry.path());
        }
    } else {
        targets.push_back(folder);
    }

    for (auto const& target : targets) {
        std::filesystem::remove_all(target, error);

        if (error.value() != 0) {
            throw std::runtime_error(std::format("Failed to remove files: {}", path));
        }
    }

    if (path != "/") {
        _RemoveEmptyFolders(folder.parent_path(), _directory.value());
    }
}

void Storage::_removeAllMemory(std::string const& path) {
    PROFILE

    std::erase_if(_files, [prefix = _GetPrefix(path)](_File const& file) {
        return file.path.starts_with(prefix);
    });
}

void Storage::_renameDisk(std::string const& from, std::string const& to) {
    PROFILE

    auto const source = _GetDiskPath(_directory.value(), from);
    auto const target = _GetDiskPath(_directory.value(), to);
    auto error = std::error_code();

    std::filesystem::create_directories(target.parent_path(), error);
    std::filesystem::rename(source, target, error);

    if (error.value() != 0) {
        throw std::runtime_error(std::format("Failed to rename file: {}", from));
    }

    _RemoveEmptyFolders(source.parent_path(), _directory.value());
}

void Storage::_renameMemory(std::string const& from, std::string const& to) {
    PROFILE

    if (auto const replaced = std::ranges::find(_files, to, &_File::path); replaced != _files.end()) {
        _files.erase(replaced);
    }

    std::ranges::find(_files, from, &_File::path)->path = to;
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
