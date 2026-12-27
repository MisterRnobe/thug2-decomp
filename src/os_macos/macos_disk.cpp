// NOT ORIGINAL - the macOS implementation of the game's disk interface.

#include "os_macos/macos_disk.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <strings.h>
#include <limits>
#include <string>
#include <memory>

#include <fcntl.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "engine/file/disk.h"

namespace fs::macos {
namespace {

constexpr uint64_t kUnixEpochSeconds = 11644473600ULL; // 1601 to 1970
constexpr uint64_t kTicksPerSecond = 10000000;
constexpr uint32_t kInvalidPosition = UINT32_MAX;

std::string native_path(const char* path)
{
    std::string native(path);
    std::replace(native.begin(), native.end(), '\\', '/');
    return native;
}

#ifdef THUG2_IOS_LEGACY
// Game scripts assume case-insensitive paths. Retry only missing read-only
// assets under Data, never saves, writes or paths with parent components.
int open_data_asset(const std::string& path, int flags)
{
    const auto root = path.rfind("/Data/");
    if (root == std::string::npos) return -1;
    auto start = root + 6;
    auto resolved = path.substr(0, start);
    while (start < path.size()) {
        const auto end = path.find('/', start);
        const auto part = path.substr(start, end - start);
        if (!part.empty() && part != ".") {
            if (part.front() == '.') return -1;
            const auto exact = resolved + part;
            if (::access(exact.c_str(), F_OK) == 0) {
                resolved = exact;
            } else {
                if (errno != ENOENT) return -1;
                DIR* dir = opendir(resolved.c_str());
                if (!dir) return -1;
                std::string match;
                while (const auto* item = readdir(dir)) {
                    if (strcasecmp(part.c_str(), item->d_name) != 0) continue;
                    if (!match.empty()) {
                        match.clear(); // ambiguous spelling
                        break;
                    }
                    match = item->d_name;
                }
                closedir(dir);
                if (match.empty()) {
                    errno = ENOENT;
                    return -1;
                }
                resolved += match;
            }
        }
        if (end == std::string::npos) break;
        resolved += '/';
        start = end + 1;
    }
    int fd;
    do {
        fd = ::open(resolved.c_str(), flags);
    } while (fd == -1 && errno == EINTR);
    return fd;
}
#endif

std::string parent_path(const std::string& path)
{
    const auto slash = path.rfind('/');
    if (slash == std::string::npos) return ".";
    return slash == 0 ? "/" : path.substr(0, slash);
}

// Offset by one so file descriptor zero does not collide with a null game handle.
DiskFile* handle(int descriptor)
{
    return descriptor < 0 ? no_file() : core::at_address<DiskFile>(static_cast<uintptr_t>(descriptor) + 1);
}

int descriptor(DiskFile* file)
{
    return file == nullptr || file == no_file() ? -1 : static_cast<int>(core::address(file) - 1);
}

bool sync_and_close(int fd)
{
    const int result = ::fsync(fd);
    const int error = errno;
    const int closed = ::close(fd);
    if (result == -1) {
        errno = error;
        return false;
    }
    return closed == 0;
}

std::FILE* native(DiskStream* stream) { return reinterpret_cast<std::FILE*>(stream); }

int open_flags(OpenSpec spec)
{
    int flags = O_CLOEXEC;
    switch (spec.access) {
    case Access::kRead:
        flags |= O_RDONLY;
        break;
    case Access::kWrite:
        flags |= O_WRONLY;
        break;
    case Access::kReadWrite:
        flags |= O_RDWR;
        break;
    }
    switch (spec.disposition) {
    case Disposition::kOpenExisting:
        break;
    case Disposition::kCreateNew:
        flags |= O_CREAT | O_EXCL;
        break;
    case Disposition::kCreateAlways:
        flags |= O_CREAT | O_TRUNC;
        break;
    case Disposition::kOpenAlways:
        flags |= O_CREAT;
        break;
    }
    return flags;
}

int seek_origin(Origin origin)
{
    switch (origin) {
    case Origin::kBegin:
        return SEEK_SET;
    case Origin::kCurrent:
        return SEEK_CUR;
    case Origin::kEnd:
        return SEEK_END;
    }
    return SEEK_SET;
}

bool file_stat(const std::string& path, FileStat* result)
{
    struct stat info{};
    if (::stat(path.c_str(), &info) == -1) {
        return false;
    }
    const bool folder = S_ISDIR(info.st_mode);
    const auto& modified = info.st_mtimespec;
    *result = {.folder = folder,
               .size = folder ? 0 : static_cast<uint64_t>(info.st_size),
               .write_time = (static_cast<uint64_t>(modified.tv_sec) + kUnixEpochSeconds) * kTicksPerSecond +
                             static_cast<uint64_t>(modified.tv_nsec) / 100};
    return true;
}

class MacDisk final : public Disk {
public:
    DiskFile* open(const char* path, OpenSpec spec) override
    {
        if (spec.hint == Hint::kOverlappedUnbuffered) {
            errno = ENOTSUP;
            return no_file();
        }
        // POSIX open has no equivalent of Win32's mandatory sharing flags.
        const auto name = native_path(path);
        int fd;
        do {
            fd = ::open(name.c_str(), open_flags(spec), 0666);
        } while (fd == -1 && errno == EINTR);
#ifdef THUG2_IOS_LEGACY
        if (fd < 0 && errno == ENOENT && spec.access == Access::kRead &&
            spec.disposition == Disposition::kOpenExisting) {
            fd = open_data_asset(name, open_flags(spec));
        }
#endif
        return handle(fd);
    }

    bool close(DiskFile* file) override { return ::close(descriptor(file)) == 0; }

    bool read(DiskFile* file, void* buffer, uint32_t length, uint32_t* bytes, void* overlapped) override
    {
        ssize_t result = -1;
        if (overlapped == nullptr) {
            do {
                result = ::read(descriptor(file), buffer, length);
            } while (result == -1 && errno == EINTR);
        } else {
            errno = ENOTSUP;
        }
        if (bytes != nullptr) {
            *bytes = result < 0 ? 0 : static_cast<uint32_t>(result);
        }
        return result >= 0;
    }

    bool write(DiskFile* file, const void* data, uint32_t length, uint32_t* written) override
    {
        uint32_t total = 0;
        const auto* cursor = static_cast<const std::byte*>(data);
        while (total < length) {
            const ssize_t count = ::write(descriptor(file), cursor + total, length - total);
            if (count < 0 && errno == EINTR) {
                continue;
            }
            if (count <= 0) {
                if (count == 0) {
                    errno = EIO;
                }
                break;
            }
            total += static_cast<uint32_t>(count);
        }
        if (written != nullptr) {
            *written = total;
        }
        return total == length;
    }

    uint32_t seek(DiskFile* file, int32_t offset, Origin origin) override
    {
        const off_t position = ::lseek(descriptor(file), offset, seek_origin(origin));
        return position < 0 ? kInvalidPosition : static_cast<uint32_t>(position);
    }

    bool seek_to(DiskFile* file, uint64_t offset) override
    {
        if (offset > static_cast<uint64_t>(std::numeric_limits<off_t>::max())) {
            errno = EOVERFLOW;
            return false;
        }
        return ::lseek(descriptor(file), static_cast<off_t>(offset), SEEK_SET) >= 0;
    }

    uint32_t size(DiskFile* file) override
    {
        uint64_t length;
        return size64(file, &length) ? static_cast<uint32_t>(length) : kInvalidPosition;
    }

    bool size64(DiskFile* file, uint64_t* size) override
    {
        struct stat info{};
        const bool ok = ::fstat(descriptor(file), &info) == 0;
        *size = ok ? static_cast<uint64_t>(info.st_size) : 0;
        return ok;
    }

    bool flush(DiskFile* file) override { return ::fsync(descriptor(file)) == 0; }

    bool overlapped_result(DiskFile*, void*, uint32_t* bytes, bool) override
    {
        *bytes = 0;
        errno = ENOTSUP;
        return false;
    }

    uint32_t last_error() override
    {
        // FileLoad tests the Win32 numbers for missing files and paths.
        switch (errno) {
        case ENOENT:
            return 2; // ERROR_FILE_NOT_FOUND
        case ENOTDIR:
            return 3; // ERROR_PATH_NOT_FOUND
        case EACCES:
        case EPERM:
            return 5; // ERROR_ACCESS_DENIED
        case EBADF:
            return 6; // ERROR_INVALID_HANDLE
        case ENOTSUP:
            return 50; // ERROR_NOT_SUPPORTED
        case EEXIST:
            return 80; // ERROR_FILE_EXISTS
        default:
            return static_cast<uint32_t>(errno);
        }
    }

    DiskStream* open_stream(const char* path, const char* mode, StreamSharing) override
    {
        return reinterpret_cast<DiskStream*>(std::fopen(native_path(path).c_str(), mode));
    }

    size_t stream_read(DiskStream* stream, void* buffer, size_t size, size_t count) override
    {
        return std::fread(buffer, size, count, native(stream));
    }

    size_t stream_write(DiskStream* stream, const void* data, size_t size, size_t count) override
    {
        return std::fwrite(data, size, count, native(stream));
    }

    int stream_seek(DiskStream* stream, long offset, int origin) override
    {
        return std::fseek(native(stream), offset, origin);
    }

    long stream_tell(DiskStream* stream) override { return std::ftell(native(stream)); }
    int stream_flush(DiskStream* stream) override { return std::fflush(native(stream)); }
    int stream_close(DiskStream* stream) override { return std::fclose(native(stream)); }

    PathKind kind(const char* path) override
    {
        FileStat info;
        if (!stat(path, &info)) {
            return PathKind::kNone;
        }
        return info.folder ? PathKind::kFolder : PathKind::kFile;
    }

    bool stat(const char* path, FileStat* result) override { return file_stat(native_path(path), result); }

    bool local_time(uint64_t write_time, LocalTime* result) override
    {
        const auto seconds = static_cast<time_t>(write_time / kTicksPerSecond) - static_cast<time_t>(kUnixEpochSeconds);
        std::tm local{};
        if (::localtime_r(&seconds, &local) == nullptr) {
            *result = {};
            return false;
        }
        *result = {.year = static_cast<uint16_t>(local.tm_year + 1900),
                   .month = static_cast<uint16_t>(local.tm_mon + 1),
                   .day = static_cast<uint16_t>(local.tm_mday),
                   .hour = static_cast<uint16_t>(local.tm_hour),
                   .minute = static_cast<uint16_t>(local.tm_min),
                   .second = static_cast<uint16_t>(local.tm_sec)};
        return true;
    }

    bool make_folder(const char* path) override { return ::mkdir(native_path(path).c_str(), 0777) == 0; }

    bool make_folders(const char* path) override
    {
        auto folder = native_path(path);
        while (folder.size() > 1 && folder.back() == '/') folder.pop_back();
        for (auto i = folder.find('/', 1); i != std::string::npos; i = folder.find('/', i + 1)) {
            if (::mkdir(folder.substr(0, i).c_str(), 0777) != 0 && errno != EEXIST) return false;
        }
        return ::mkdir(folder.c_str(), 0777) == 0;
    }

    bool remove(const char* path) override { return ::unlink(native_path(path).c_str()) == 0; }

    bool replace(const char* from, const char* to, bool write_through) override
    {
        const auto source = native_path(from);
        const auto destination = native_path(to);
        if (write_through) {
            const int fd = ::open(source.c_str(), O_RDONLY | O_CLOEXEC);
            if (fd == -1 || !sync_and_close(fd)) {
                return false;
            }
        }
        if (std::rename(source.c_str(), destination.c_str()) != 0) {
            return false;
        }
        if (!write_through) {
            return true;
        }
        const auto source_folder = parent_path(source);
        const auto destination_folder = parent_path(destination);
        for (const auto& folder : {destination_folder, source_folder}) {
            const int fd = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
            if (fd == -1 || !sync_and_close(fd)) {
                return false;
            }
            if (source_folder == destination_folder) {
                break;
            }
        }
        return true;
    }

    bool list(const char* pattern, FoundVisitor& visitor) override
    {
        const auto path = native_path(pattern);
        const auto parent = parent_path(path);
        auto mask = path.substr(path.rfind('/') + 1);
        if (mask == "*.*") mask = "*";
        std::unique_ptr<DIR, decltype(&closedir)> directory(::opendir(parent.c_str()), &closedir);
        if (!directory) return false;
        bool matched = false;
        while (const auto* entry = ::readdir(directory.get())) {
            const std::string name(entry->d_name);
            if (name == "." || name == "..") continue;
            FileStat info;
            if (::fnmatch(mask.c_str(), name.c_str(), FNM_CASEFOLD) != 0 || !file_stat(parent + "/" + name, &info)) {
                continue;
            }
            matched = true;
            if (!visitor.found({.name = name.c_str(),
                                .folder = info.folder,
                                .size_low = static_cast<uint32_t>(info.size),
                                .write_time = info.write_time})) {
                break;
            }
        }
        return matched;
    }

    bool free_space(uint64_t* available) override
    {
        struct statvfs space{};
        if (::statvfs(".", &space) == -1) {
            return false;
        }
        *available = static_cast<uint64_t>(space.f_bavail) * space.f_frsize;
        return true;
    }
};

} // namespace

Disk& disk()
{
    static MacDisk disk;
    return disk;
}

} // namespace fs::macos
