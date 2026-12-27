// Build an independent, uncompressed PRE image. Never modify Data in place.
#include "formats/pre_format.h"
#include "formats/lzss.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

using Bytes = std::vector<uint8_t>;
using Record = pre_format::FileRecord;
namespace fs = std::filesystem;
constexpr size_t limit = 256u << 20;
static void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

static std::vector<Record> parse(const Bytes& data)
{
    util::ByteReader reader(data);
    pre_format::ArchiveHeader h;
    check(pre_format::read_archive_header(reader, &h) && h.total_size == data.size(), "invalid header");
    std::vector<Record> records;
    size_t total = 0;
    for (int i = 0; i < h.file_count; ++i) {
        Record r;
        check(pre_format::read_file_record(reader, &r), "invalid record");
        total += (size_t(r.size) + 15) & ~size_t(15);
        check(total <= limit, "oversized archive");
        records.push_back(r);
    }
    check(!reader.remaining(), "trailing data");
    return records;
}

static void extract(const Record& r, uint8_t* out)
{
    if (!r.size) {
        check(!r.compressed_size, "invalid empty entry");
    } else if (r.compressed_size) {
        size_t written = 0;
        check(lzss::unpack(r.data, r.compressed_size, out, r.size, &written) && written == size_t(r.size),
              "invalid LZSS stream");
    } else {
        std::memcpy(out, r.data, r.size);
    }
}

static Bytes repack(const Bytes& src, const std::vector<Record>& records)
{
    Bytes result(src.begin(), src.begin() + pre_format::kHeaderSize);
    for (const auto& r : records) {
        auto header = result.size();
        result.insert(result.end(), src.data() + r.offset, r.data);
        std::fill_n(result.data() + header + 4, 4, uint8_t{0});
        const auto start = result.size();
        result.resize((start + r.size + 3) & ~size_t(3));
        extract(r, result.data() + start);
    }
    check(result.size() <= limit, "oversized output");
    for (unsigned i = 0; i < 4; ++i) result[i] = uint8_t(result.size() >> (8*i));
    const auto decoded = parse(result);
    check(records.size() == decoded.size(), "entry count mismatch");
    Bytes scratch;
    for (size_t i = 0; i < records.size(); ++i) {
        const auto& a = records[i];
        const auto& b = decoded[i];
        check(!b.compressed_size && a.size == b.size && a.checksum == b.checksum &&
              a.name_size == b.name_size && !std::memcmp(a.name, b.name, a.name_size), "metadata mismatch");
        scratch.resize(a.size);
        extract(a, scratch.data());
        check(!a.size || !std::memcmp(scratch.data(), b.data, a.size), "payload mismatch");
    }
    return result;
}

// Model packs::load_pre payload extraction into a warm 16-byte-aligned arena.
// Excludes filesystem I/O, allocation, registration, and rendering.
static double timed(const std::vector<Record>& records, Bytes& arena)
{
    const auto start = std::chrono::steady_clock::now();
    size_t pos = 0;
    for (const auto& r : records) {
        extract(r, arena.data()+pos);
        pos += (size_t(r.size)+15) & ~size_t(15);
    }
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-start).count();
}

static void run(const fs::path& path, const fs::path& dest, bool benchmark)
{
    const auto length = fs::file_size(path);
    check(length > 0 && length <= limit, "invalid input size");
    Bytes src(length);
    std::ifstream input(path, std::ios::binary);
    check(bool(input.read(reinterpret_cast<char*>(src.data()), length)), "read failed");
    auto records = parse(src);
    auto result = repack(src, records);
    size_t raw = 0, packed = 0, arenaSize = 0;
    for (const auto& r : records) {
        raw += r.size;
        packed += r.compressed_size != 0;
        arenaSize += (size_t(r.size)+15) & ~size_t(15);
    }
    if (!dest.empty()) {
        for (auto suffix : {".ppf", ".ppd"}) {
            auto patch = path;
            check(!fs::exists(patch.replace_extension(suffix)), "offset-based language patch present");
        }
        auto output = dest / path.filename();
        auto* file = std::fopen(output.c_str(), "wbx");
        check(file != nullptr, "output exists or is inaccessible");
        bool ok = std::fwrite(result.data(), 1, result.size(), file) == result.size();
        check(!std::fclose(file) && ok, "write failed");
    }
    std::printf("%s records=%zu compressed=%zu input=%zu output=%zu payload=%zu arena=%zu",
                path.filename().c_str(), records.size(), packed, src.size(), result.size(), raw, arenaSize);
    if (benchmark) {
        auto flat = parse(result);
        Bytes a(arenaSize+16), b(arenaSize+16);
        std::vector<double> before, after;
        for (int i = 0; i < 13; ++i) {
            double x, y;
            if (i%2) { x = timed(records,a); y = timed(flat,b); }
            else { y = timed(flat,b); x = timed(records,a); }
            check(a == b, "arena mismatch");
            if (i >= 2) { before.push_back(x); after.push_back(y); }
        }
        std::sort(before.begin(), before.end());
        std::sort(after.begin(), after.end());
        std::printf(" original_ms=%.3f flat_ms=%.3f", before[5], after[5]);
    }
    std::puts("");
}

int main(int argc, char** argv)
{
    int first = 1;
    fs::path dest;
    bool benchmark = false;
    if (argc >= 3 && std::string_view(argv[first]) == "--bench") { benchmark = true; ++first; }
    if (argc > first + 2 && std::string_view(argv[first]) == "--out") {
        dest = argv[first+1];
        fs::create_directories(dest);
        first += 2;
    }
    if (argc <= first) return 2;
    for (int i = first; i < argc; ++i) {
        try { run(argv[i], dest, benchmark); }
        catch (const std::exception& e) { std::fprintf(stderr,"%s: %s\n",argv[i],e.what()); return 1; }
    }
}
