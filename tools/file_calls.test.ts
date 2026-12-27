// NOT ORIGINAL - where files may be opened (docs/architecture.md "The file system seam"): only the Win32 file backend
// (src/fs_win32) calls the operating system's and the C runtime's file functions, and only app/ installs it. The
// engine, the game, the editor, the front end and the dev tools reach files through fs::Disk (engine/file/disk.h) and
// the game's data files through fs::FileSystem (engine/file/file_system.h). The platform layer keeps its own: the run
// log, the ini and the crash reports, which must work before anything is installed and while the game is failing; the
// offline checks (src/tests, and the level editor's check program src/editor/check - its typing corpus) read their
// inputs directly. src/retail_limits isn't part of the game (the original game's
// limits DLL and its check: a log, an ini, the exe files it checks) and has no fs::Disk to go through.

import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { join, relative } from "node:path";
import { test } from "node:test";

const SRC = join(import.meta.dirname, "..", "src");

// A source file's text without its comments (a "// (fopen)" note isn't a call).
function code(text: string): string {
    return text.replace(/\/\*[\s\S]*?\*\//g, "").replace(/\/\/.*$/gm, "");
}

// The source files (relative to src/, / separators) whose code matches `pattern`.
function using(pattern: RegExp): string[] {
    const found: string[] = [];
    const walk = (folder: string): void => {
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            const path = join(folder, entry.name);
            if (entry.isDirectory()) walk(path);
            else if (/\.(cpp|h)$/.test(entry.name) && pattern.test(code(readFileSync(path, "utf8"))))
                found.push(relative(SRC, path).replaceAll("\\", "/"));
        }
    };
    walk(SRC);
    return found.sort();
}

// The folders that may call the file functions themselves.
const ALLOWED = ["fs_win32/", "os_macos/", "platform/", "tests/", "retail_limits/", "editor/check/"];
const outside = (names: string[]): string[] =>
    names.filter((name) => !ALLOWED.some((folder) => name.startsWith(folder)));

// Win32's file calls, the C runtime's streams, the C++ streams and std::filesystem.
const FILE_CALLS = new RegExp(
    String.raw`\b(CreateFile[AW]?|ReadFile(Ex)?|WriteFile(Ex)?|SetFilePointer(Ex)?|GetFileSize(Ex)?|FlushFileBuffers|` +
        "GetOverlappedResult|DeleteFile[AW]|MoveFile(Ex)?[AW]|CopyFile[AW]?|CreateDirectory[AW]|RemoveDirectory[AW]|" +
        "FindFirstFile[AW]|FindNextFile[AW]|GetFileAttributes(Ex)?[AW]|GetDiskFreeSpace(Ex)?[AW]|" +
        String.raw`fopen|fopen_s|_fsopen|_wfopen|_wfopen_s|_wfsopen|freopen|_open|_wopen|_sopen_s|fread|fseek|ftell|fclose|fgets|fscanf)\s*\(|` +
        String.raw`\bstd::(i|o)?fstream\b|\bstd::filesystem::|#\s*include\s*<(fstream|filesystem)>`,
);

test("file calls stay within backends, tools and known Apple asset and diagnostic paths", () => {
    const callers = using(FILE_CALLS);
    // Exact exceptions for the existing Apple localization assets, route inputs,
    // baked geometry and diagnostic captures. Keep new callers visible.
    assert.deepEqual(outside(callers), [
        "engine/ui/ru_caption.h",
        "media_ffmpeg/ffmpeg_sound.cpp",
        "os_ios/boston_run.h",
        "os_ios/city_survey.h",
        "os_ios/engine_entry.cpp",
        "os_ios/isolate.cpp",
        "render_mobile/gles/baked_store.h",
        "render_mobile/gles/boston_store.h",
        "render_mobile/gles/frame_capture.h",
        "render_mobile/gles/jump_trace.cpp",
        "render_mobile/gles/water_snapshot.cpp",
        "render_mobile/level.cpp",
        "render_mobile/pvs.h",
        "render_pc/text.cpp",
    ]);
    assert.ok(callers.includes("fs_win32/win32_disk.cpp"), "fs_win32/win32_disk.cpp makes the calls");
});

test("file output stays within backends, tools and known diagnostic writers", () => {
    // fwrite / fflush / fputs on a FILE*: base/core/format.h's print_to writes to the FILE* it is given (stdout), and
    // opens none.
    const writers = using(/\b(fwrite|fflush|fputs|fprintf)\s*\(/);
    assert.deepEqual(
        outside(writers).filter((name) => name !== "base/core/format.h"),
        [
            "engine/audio/music_player.cpp",
            "engine/gfx/rig.cpp",
            "engine/objects/cutscene_play.cpp",
            "engine/ui/ru_caption.h",
            "os_ios/isolate.cpp",
            "render_mobile/gles/audit.h",
            "render_mobile/gles/frame_capture.h",
            "render_mobile/gles/gles_draw.cpp",
            "render_mobile/gles/jump_trace.cpp",
            "render_mobile/gles/water_snapshot.cpp",
            "render_mobile/level.cpp",
        ],
    );
});

// (the Vulkan Gpu check and the movie codec check are programs of their own: they install the disk the Gpu writes the
// screen shot's JPEG through / the FFmpeg codec reads the movies through; the automation file check: the command file's
// looks go through it; the start-up files check: the disk the read-ahead stands in front of; the language copy check:
// the disk and the game's own data sources the copies are read through; the whole-write check: the disk its faults are
// put in front of)
const OWN_DISK = new Set([
    "fs_win32/win32_disk.cpp",
    "tests/vulkan_gpu_check.cpp",
    "tests/automation_file_check.cpp",
    "tests/boot_files_check.cpp",
    "tests/language_copy_check.cpp",
    "tests/netsec_check.cpp",
    "tests/whole_write_check.cpp",
]);
test("only entry points and dedicated checks install the disk and data sources", () => {
    const pickers = using(/^\s*#\s*include\s*"fs_win32\/win32_disk\.h"/m);
    assert.deepEqual(
        pickers.filter((name) => !name.startsWith("app/") && !OWN_DISK.has(name)),
        [],
    );
    assert.ok(pickers.includes("app/main.cpp"), "app/main.cpp installs the disk");
    const adders = using(/\bfile_system\(\)\s*\.\s*add\s*\(/);
    assert.deepEqual(adders, ["app/macos_game_main.cpp", "app/main.cpp", "os_ios/engine_entry.cpp", "tests/language_copy_check.cpp"]);
});
