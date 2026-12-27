#pragma once
#include "formats/pre_format.h"
#include "formats/lzss.h"
#include <cstdlib>

inline int load_boot_archive(NSData* archive)
{
    util::ByteReader reader(archive.bytes, archive.length);
    pre_format::ArchiveHeader header;
    if (!pre_format::read_archive_header(reader, &header) || header.file_count <= 0) return 0;
    for (int i = 0; i < header.file_count; ++i) {
        pre_format::FileRecord file;
        if (!pre_format::read_file_record(reader, &file)) return 0;
        if (file.compressed_size) {
            auto* bytes = static_cast<uint8_t*>(std::malloc(file.size));
            if (!bytes) return 0;
            size_t written = 0;
            bool ok = lzss::unpack(file.data, file.compressed_size, bytes, file.size, &written);
            std::free(bytes);
            if (!ok || written != file.size) return 0;
        }
    }
    return header.file_count;
}
