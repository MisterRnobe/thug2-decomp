#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include <unistd.h>

#include "engine/file/disk.h"
#include "os_macos/macos_disk.h"

namespace {

void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

class Match final : public fs::FoundVisitor {
public:
    bool found(const fs::Found& file) override
    {
        name = file.name;
        size = file.size_low;
        return false;
    }

    std::string name;
    uint32_t size = 0;
};

} // namespace

int main()
{
    auto scratch = (std::filesystem::temp_directory_path() / "thug2-disk.XXXXXX").string();
    require(::mkdtemp(scratch.data()) != nullptr, "create temporary test directory");

    auto& disk = fs::macos::disk();
    const auto folder = scratch + "\\Data\\Save";
    const auto path = folder + "\\slot.bin";
    const auto destination = folder + "\\new.bin";
    require(disk.make_folders(folder.c_str()), "create nested folders with Windows separators");

    auto* file = disk.open(path.c_str(), {});
    require(file == fs::no_file() && disk.last_error() == 2, "missing file returns the FileLoad error");
    const fs::OpenSpec create{.access = fs::Access::kReadWrite, .disposition = fs::Disposition::kCreateNew};
    file = disk.open(path.c_str(), create);
    require(file != fs::no_file() && file != nullptr, "create file");
    auto* duplicate = disk.open(path.c_str(), create);
    require(duplicate == fs::no_file(), "exclusive creation fails if the name exists");

    constexpr std::string_view contents = "save";
    uint32_t count = 0;
    require(disk.write(file, contents.data(), contents.size(), &count) && count == contents.size(), "write bytes");
    require(disk.size(file) == contents.size(), "report file size");
    require(disk.seek(file, 0, fs::Origin::kBegin) == 0, "rewind file");
    std::array<char, 8> buffer{};
    require(disk.read(file, buffer.data(), buffer.size(), &count, nullptr) && count == contents.size() &&
                std::string_view(buffer.data(), count) == contents,
            "read a short file into a longer buffer");
    require(disk.read(file, buffer.data(), buffer.size(), &count, nullptr) && count == 0, "read at EOF");
    require(disk.seek_to(file, UINT64_C(1) << 32) && disk.seek(file, 1, fs::Origin::kCurrent) == 1,
            "seek past the 32-bit boundary");
    require(disk.flush(file) && disk.close(file), "flush and close");

    auto* stream = disk.open_stream(destination.c_str(), "wb", fs::StreamSharing::kAll);
    require(stream != nullptr, "open a buffered stream");
    require(disk.stream_write(stream, "x", 1, 1) == 1 && disk.stream_close(stream) == 0, "write the old slot");
    require(disk.replace(path.c_str(), destination.c_str(), true), "replace an existing slot");
    require(disk.kind(path.c_str()) == fs::PathKind::kNone, "source path removed");
    require(disk.kind(folder.c_str()) == fs::PathKind::kFolder, "recognize a directory");

    fs::FileStat info;
    fs::LocalTime local;
    require(disk.stat(destination.c_str(), &info) && info.size == contents.size(), "stat the replacement");
    require(disk.local_time(info.write_time, &local) && local.year >= 2020, "convert the file timestamp");
    Match match;
    require(disk.list((folder + "\\*.BIN").c_str(), match) && match.name == "new.bin" && match.size == contents.size(),
            "list using a case-insensitive wildcard");

    uint64_t available = 0;
    require(disk.free_space(&available) && available != 0, "query free space");
    require(disk.remove(destination.c_str()), "remove the slot");
    std::filesystem::remove_all(scratch);
}
