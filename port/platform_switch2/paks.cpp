// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// OpenRAC on Switch 2: a level's extracted files read out of one archive, <levels>/level_XX.pak
// (tools/pack_levels.py), as if they were still the folder <levels>/level_XX. Tens of thousands of
// small files are slow to copy onto a card; one file a level is not.
//
// The SD card's device (fsdev's "sdmc") is wrapped: a path under <home>/data/port/<version>/<level>
// whose <level>.pak exists, and whose folder has no manifest.json of its own (a level extracted
// loose again wins over its archive), is answered from the archive; everything else goes to the
// card as before. Every reader in the port (std::filesystem, ifstream, stdio, stb_image, cgltf)
// goes through the C library's devices, so none of them changes.
//
// The archive (little-endian): "OPAK", u32 version 1, u32 file count, u32 names' size, u64 the
// data's start; then per file u64 offset (from the archive's start), u64 size, u32 name offset
// (into the names), u32 name length; then the names (paths relative to the level's folder, '/'
// between parts); then the files' bytes.
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <climits>
#include <fcntl.h>
#include <sys/syslimits.h>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <switch.h>

#include "trace.h"

namespace {

// A folder whose level folders may be archives, on the card, without the device's name: the
// extracted game's levels (<home>/data/port/<version>, any version) and the custom maps' converted
// levels (<home>/maps/port and the other map folders listed in openrac_switch2_mount_paks).
struct Parent {
    std::string path;
    // True when the level folders are one folder further down, in any folder (the version's).
    bool any_folder = false;
};
std::vector<Parent> g_parents;
// The card's own device, which every call not about an archive goes to.
const devoptab_t* g_card = nullptr;
// The wrapper put in its place.
devoptab_t g_device;
// The card's file system, which the archives are read from directly (positioned reads, safe from
// any thread).
FsFileSystem* g_fs = nullptr;

// A file in an archive: where its bytes are.
struct Entry {
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};

// What a folder in an archive holds.
struct Child {
    std::string name;
    bool folder = false;
    std::uint64_t size = 0;
};

// One level's archive, open for the whole run once read.
struct Level {
    FsFile file{};
    // The archive's last change, every file's and folder's time.
    std::uint64_t modified = 0;
    // Each file, by its path in the level's folder.
    std::unordered_map<std::string, Entry> files;
    // Each folder's contents, by its path in the level's folder ("" the level's own).
    std::unordered_map<std::string, std::vector<Child>> folders;
};

// A file opened from an archive (in the device's file memory).
struct PakFile {
    const Level* level = nullptr;
    Entry entry;
    std::uint64_t at = 0;
};

// A folder of an archive being listed (in the device's folder memory).
struct PakFolder {
    const Level* level = nullptr;
    const std::vector<Child>* children = nullptr;
    std::size_t next = 0;
};

std::mutex g_mutex;
// Each level looked at, by its folder's path: its archive, or none when it is read from the card.
std::unordered_map<std::string, std::unique_ptr<Level>> g_levels;
// The files and folders opened from archives.
std::unordered_set<void*> g_files;
std::unordered_set<void*> g_folders;
// The levels' parents being listed from the card, whose archives show as folders: their paths.
std::unordered_map<void*, std::string> g_listings;

// The path as the card names it: no device, one '/' between parts, "." and ".." resolved. Empty for
// a path relative to the current folder, which no level's path is.
std::string card_path(const char* path) {
    std::string_view rest = path;

    // The device's name is dropped.
    if (const auto colon = rest.find(':'); colon != std::string_view::npos) {
        rest.remove_prefix(colon + 1);
    }

    // Only a path from the card's root names a level.
    if (rest.empty() || rest.front() != '/') {
        return {};
    }

    std::string out;

    // Each part between slashes.
    while (!rest.empty()) {
        const auto slash = rest.find('/');
        const std::string_view part = rest.substr(0, slash);
        rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);

        // "." and empty parts name the same folder.
        if (part.empty() || part == ".") {
            continue;
        }

        // ".." leaves the last part.
        if (part == "..") {
            if (const auto last = out.rfind('/'); last != std::string::npos) {
                out.erase(last);
            }

            continue;
        }

        out += '/';
        out += part;
    }

    return out.empty() ? std::string("/") : out;
}

// Reads `size` bytes at `offset` of an archive.
bool read_at(FsFile& file, std::uint64_t offset, void* into, std::uint64_t size) {
    u64 read = 0;

    return R_SUCCEEDED(fsFileRead(&file, static_cast<s64>(offset), into, size, FsReadOption_None, &read))
           && read == size;
}

// Reads the archive at `path`; none when there is none or it is not one.
std::unique_ptr<Level> open_level(const std::string& path) {
    auto level = std::make_unique<Level>();

    // No archive: the level is the card's.
    if (path.size() >= FS_MAX_PATH || R_FAILED(fsFsOpenFile(g_fs, path.c_str(), FsOpenMode_Read, &level->file))) {
        return nullptr;
    }

    // Closes the archive when it cannot be read.
    const auto fail = [&](const char* why) {
        openrac_switch2_trace("paks: %s: %s", path.c_str(), why);
        fsFileClose(&level->file);
        return nullptr;
    };

    unsigned char head[24];

    // "OPAK", version 1.
    if (!read_at(level->file, 0, head, sizeof head) || std::memcmp(head, "OPAK", 4) != 0) {
        return fail("not an archive");
    }

    std::uint32_t version = 0, count = 0, names_size = 0;
    std::memcpy(&version, head + 4, 4);
    std::memcpy(&count, head + 8, 4);
    std::memcpy(&names_size, head + 12, 4);

    // Only version 1 is known.
    if (version != 1) {
        return fail("an archive of another version");
    }

    std::vector<unsigned char> table(static_cast<std::size_t>(count) * 24 + names_size);

    // The table and the names, in one read.
    if (!read_at(level->file, sizeof head, table.data(), table.size())) {
        return fail("its table cannot be read");
    }

    const char* const names = reinterpret_cast<const char*>(table.data()) + static_cast<std::size_t>(count) * 24;
    level->files.reserve(count);
    level->folders[""];

    // Each file, and the folders on its path.
    for (std::uint32_t i = 0; i < count; ++i) {
        const unsigned char* row = table.data() + static_cast<std::size_t>(i) * 24;
        Entry entry;
        std::uint32_t name_at = 0, name_size = 0;
        std::memcpy(&entry.offset, row, 8);
        std::memcpy(&entry.size, row + 8, 8);
        std::memcpy(&name_at, row + 16, 4);
        std::memcpy(&name_size, row + 20, 4);

        // A name outside the names is a broken archive.
        if (static_cast<std::uint64_t>(name_at) + name_size > names_size || name_size == 0) {
            return fail("a name outside its table");
        }

        const std::string name(names + name_at, name_size);
        std::size_t start = 0;

        // Each folder on the way, listed in its parent once.
        for (std::size_t slash = name.find('/'); slash != std::string::npos; slash = name.find('/', start)) {
            const std::string parent = name.substr(0, start == 0 ? 0 : start - 1);
            const std::string folder = name.substr(0, slash);

            // A folder seen first here is added to its parent.
            if (level->folders.find(folder) == level->folders.end()) {
                level->folders[folder];
                level->folders[parent].push_back({name.substr(start, slash - start), true, 0});
            }

            start = slash + 1;
        }

        level->folders[name.substr(0, start == 0 ? 0 : start - 1)].push_back({name.substr(start), false, entry.size});
        level->files.emplace(name, entry);
    }

    FsTimeStampRaw stamp{};

    // Every file has the archive's time, so a cache keyed on it sees a new archive.
    if (R_SUCCEEDED(fsFsGetFileTimeStampRaw(g_fs, path.c_str(), &stamp)) && stamp.is_valid) {
        level->modified = stamp.modified;
    }

    openrac_switch2_trace("paks: %s, %u files", path.c_str(), count);

    return level;
}

// The archive of the level folder `folder` (a card path), or none when the card has the level.
const Level* level_of(const std::string& folder) {
    // A level already looked at.
    {
        std::lock_guard lock(g_mutex);

        if (const auto found = g_levels.find(folder); found != g_levels.end()) {
            return found->second.get();
        }
    }

    // Looked at without the lock: opening the archive logs a line to boot.txt, which is a file on
    // the card and so goes through this device's write, which takes the lock (held here, the
    // program froze at the first level read from an archive).
    FsDirEntryType type{};
    const std::string manifest = folder + "/manifest.json";
    // A level whose folder has its manifest was extracted loose: the card's.
    const bool loose = manifest.size() < FS_MAX_PATH
                       && R_SUCCEEDED(fsFsGetEntryType(g_fs, manifest.c_str(), &type))
                       && type == FsDirEntryType_File;
    auto level = loose ? nullptr : open_level(folder + ".pak");

    // Neither a loose level nor an archive: looked for again next time (a map's archive put on the
    // card while the program runs is found).
    if (!loose && level == nullptr) {
        return nullptr;
    }

    std::lock_guard lock(g_mutex);
    const auto [kept, added] = g_levels.try_emplace(folder, std::move(level));

    // Another thread opened it meanwhile: its copy is kept, this one closed.
    if (!added && level != nullptr) {
        fsFileClose(&level->file);
    }

    return kept->second.get();
}

// Where a path is: in an archive (its level and its path in the level's folder), or on the card.
struct Place {
    const Level* level = nullptr;
    std::string inside;
};

// Where a card path's level folder ends in it (after the parent and the level's name), and where
// that level's name starts; npos when the path is in no level folder's parent.
struct Split {
    std::size_t name = std::string::npos;
    std::size_t end = std::string::npos;
};

Split split(const std::string& own) {
    // Each parent of level folders.
    for (const Parent& parent : g_parents) {
        if (own.size() <= parent.path.size() + 1 || own.compare(0, parent.path.size(), parent.path) != 0
            || own[parent.path.size()] != '/') {
            continue;
        }

        std::size_t name = parent.path.size() + 1;

        // The version's folder first.
        if (parent.any_folder) {
            const std::size_t slash = own.find('/', name);

            if (slash == std::string::npos) {
                continue;
            }

            name = slash + 1;
        }

        return {name, own.find('/', name)};
    }

    return {};
}

// The level folder of a card path, with the path in it, when the level is read from an archive.
Place place_of(const char* path) {
    const std::string own = card_path(path);
    const Split at = split(own);

    // Not in a level folder.
    if (at.name == std::string::npos || at.name >= own.size()) {
        return {};
    }

    const Level* const level = level_of(own.substr(0, at.end));

    // A level without an archive is the card's.
    if (level == nullptr) {
        return {};
    }

    return {level, at.end == std::string::npos ? std::string{} : own.substr(at.end + 1)};
}

// The card path of `path` when it is a parent of level folders, else empty.
std::string levels_folder(const char* path) {
    const std::string own = card_path(path);

    // Each parent: the folder itself, or one folder in it when the levels are a folder further.
    for (const Parent& parent : g_parents) {
        if (!parent.any_folder && own == parent.path) {
            return own;
        }

        if (parent.any_folder && own.size() > parent.path.size() + 1
            && own.compare(0, parent.path.size(), parent.path) == 0 && own[parent.path.size()] == '/'
            && own.find('/', parent.path.size() + 1) == std::string::npos) {
            return own;
        }
    }

    return {};
}

// Fills `st` for a file of `size` bytes, or a folder.
void describe(struct stat* st, const Level& level, bool folder, std::uint64_t size) {
    std::memset(st, 0, sizeof *st);
    st->st_mode = folder ? (S_IFDIR | 0555) : (S_IFREG | 0444);
    st->st_nlink = 1;
    st->st_size = folder ? 0 : static_cast<off_t>(size);
    st->st_blksize = 512;
    st->st_blocks = (st->st_size + 511) / 512;
    st->st_atime = st->st_mtime = st->st_ctime = static_cast<time_t>(level.modified);
}

// stat and lstat: a file or folder of an archive, else the card's.
int stat_any(struct _reent* r, const char* file, struct stat* st, bool link) {
    const Place place = place_of(file);

    // In an archive: a folder or a file it has; what it does not have is looked for on the card.
    if (place.level != nullptr) {
        if (place.level->folders.contains(place.inside)) {
            describe(st, *place.level, true, 0);
            return 0;
        }

        if (const auto found = place.level->files.find(place.inside); found != place.level->files.end()) {
            describe(st, *place.level, false, found->second.size);
            return 0;
        }
    }

    return link && g_card->lstat_r ? g_card->lstat_r(r, file, st) : g_card->stat_r(r, file, st);
}

int pak_stat(struct _reent* r, const char* file, struct stat* st) {
    return stat_any(r, file, st, false);
}

int pak_lstat(struct _reent* r, const char* file, struct stat* st) {
    return stat_any(r, file, st, true);
}

// True when `fd` was opened from an archive.
bool own_file(void* fd) {
    std::lock_guard lock(g_mutex);
    return g_files.contains(fd);
}

int pak_open(struct _reent* r, void* fd, const char* path, int flags, int mode) {
    const Place place = place_of(path);

    // A file of an archive is read only; a folder is not a file.
    if (place.level != nullptr) {
        if (place.level->folders.contains(place.inside)) {
            r->_errno = EISDIR;
            return -1;
        }

        if (const auto found = place.level->files.find(place.inside); found != place.level->files.end()) {
            if ((flags & O_ACCMODE) != O_RDONLY || (flags & (O_TRUNC | O_APPEND)) != 0) {
                r->_errno = EROFS;
                return -1;
            }

            new (fd) PakFile{place.level, found->second, 0};
            std::lock_guard lock(g_mutex);
            g_files.insert(fd);
            return 0;
        }
    }

    return g_card->open_r(r, fd, path, flags, mode);
}

int pak_close(struct _reent* r, void* fd) {
    // A file of an archive has nothing to close.
    {
        std::lock_guard lock(g_mutex);

        if (g_files.erase(fd) != 0) {
            static_cast<PakFile*>(fd)->~PakFile();
            return 0;
        }
    }

    return g_card->close_r(r, fd);
}

ssize_t pak_read(struct _reent* r, void* fd, char* ptr, size_t len) {
    // The card's own file.
    if (!own_file(fd)) {
        return g_card->read_r(r, fd, ptr, len);
    }

    auto* file = static_cast<PakFile*>(fd);
    const std::uint64_t left = file->at < file->entry.size ? file->entry.size - file->at : 0;
    const std::uint64_t size = len < left ? len : left;

    // At the end.
    if (size == 0) {
        return 0;
    }

    u64 read = 0;

    // From the file's place in the archive.
    if (R_FAILED(fsFileRead(
            const_cast<FsFile*>(&file->level->file),
            static_cast<s64>(file->entry.offset + file->at),
            ptr,
            size,
            FsReadOption_None,
            &read
        ))) {
        r->_errno = EIO;
        return -1;
    }

    file->at += read;
    return static_cast<ssize_t>(read);
}

ssize_t pak_write(struct _reent* r, void* fd, const char* ptr, size_t len) {
    // An archive's file is read only.
    if (own_file(fd)) {
        r->_errno = EBADF;
        return -1;
    }

    return g_card->write_r(r, fd, ptr, len);
}

off_t pak_seek(struct _reent* r, void* fd, off_t pos, int dir) {
    // The card's own file.
    if (!own_file(fd)) {
        return g_card->seek_r(r, fd, pos, dir);
    }

    auto* file = static_cast<PakFile*>(fd);
    const off_t from = dir == SEEK_SET   ? 0
                       : dir == SEEK_CUR ? static_cast<off_t>(file->at)
                       : dir == SEEK_END ? static_cast<off_t>(file->entry.size)
                                         : -1;

    // An unknown origin or a place before the start.
    if (from < 0 || from + pos < 0) {
        r->_errno = EINVAL;
        return -1;
    }

    file->at = static_cast<std::uint64_t>(from + pos);
    return from + pos;
}

int pak_fstat(struct _reent* r, void* fd, struct stat* st) {
    // The card's own file.
    if (!own_file(fd)) {
        return g_card->fstat_r(r, fd, st);
    }

    const auto* file = static_cast<PakFile*>(fd);
    describe(st, *file->level, false, file->entry.size);
    return 0;
}

int pak_ftruncate(struct _reent* r, void* fd, off_t len) {
    // An archive's file is read only.
    if (own_file(fd)) {
        r->_errno = EBADF;
        return -1;
    }

    return g_card->ftruncate_r ? g_card->ftruncate_r(r, fd, len) : (r->_errno = ENOSYS, -1);
}

int pak_fsync(struct _reent* r, void* fd) {
    // Nothing to write back.
    if (own_file(fd)) {
        return 0;
    }

    return g_card->fsync_r ? g_card->fsync_r(r, fd) : 0;
}

DIR_ITER* pak_diropen(struct _reent* r, DIR_ITER* dir, const char* path) {
    const Place place = place_of(path);

    // A folder of an archive is listed from its table; a file is not a folder.
    if (place.level != nullptr) {
        if (const auto found = place.level->folders.find(place.inside); found != place.level->folders.end()) {
            new (dir->dirStruct) PakFolder{place.level, &found->second, 0};
            std::lock_guard lock(g_mutex);
            g_folders.insert(dir);
            return dir;
        }

        if (place.level->files.contains(place.inside)) {
            r->_errno = ENOTDIR;
            return nullptr;
        }
    }

    DIR_ITER* const opened = g_card->diropen_r(r, dir, path);

    // A parent of level folders, whose archives are listed as the levels' folders.
    if (opened != nullptr) {
        if (std::string parent = levels_folder(path); !parent.empty()) {
            std::lock_guard lock(g_mutex);
            g_listings[opened] = std::move(parent);
        }
    }

    return opened;
}

// The folder listed from an archive, or none.
PakFolder* own_folder(DIR_ITER* dir) {
    std::lock_guard lock(g_mutex);
    return g_folders.contains(dir) ? static_cast<PakFolder*>(dir->dirStruct) : nullptr;
}

int pak_dirreset(struct _reent* r, DIR_ITER* dir) {
    // From the first child again.
    if (PakFolder* folder = own_folder(dir)) {
        folder->next = 0;
        return 0;
    }

    return g_card->dirreset_r(r, dir);
}

int pak_dirnext(struct _reent* r, DIR_ITER* dir, char* filename, struct stat* filestat) {
    // The archive's folder's next child.
    if (PakFolder* folder = own_folder(dir)) {
        if (folder->next >= folder->children->size()) {
            r->_errno = ENOENT;
            return -1;
        }

        const Child& child = (*folder->children)[folder->next++];
        std::strncpy(filename, child.name.c_str(), NAME_MAX);
        filename[NAME_MAX] = '\0';

        if (filestat != nullptr) {
            describe(filestat, *folder->level, child.folder, child.size);
        }

        return 0;
    }

    std::string parent;
    {
        std::lock_guard lock(g_mutex);

        if (const auto found = g_listings.find(dir); found != g_listings.end()) {
            parent = found->second;
        }
    }

    // Not a parent of level folders: the card's listing as it is.
    if (parent.empty()) {
        return g_card->dirnext_r(r, dir, filename, filestat);
    }

    // There an archive shows as its level's folder, and a level folder left beside its archive is
    // not shown twice.
    for (;;) {
        struct stat own {};
        struct stat* const st = filestat != nullptr ? filestat : &own;
        const int result = g_card->dirnext_r(r, dir, filename, st);

        // The end, or an error.
        if (result != 0) {
            return result;
        }

        const std::size_t size = std::strlen(filename);

        // An archive read for its level: listed as the level's folder.
        if (size > 4 && std::strcmp(filename + size - 4, ".pak") == 0) {
            const std::string stem(filename, size - 4);

            if (const Level* level = level_of(parent + "/" + stem)) {
                filename[size - 4] = '\0';
                describe(st, *level, true, 0);
            }

            return 0;
        }

        // A folder whose level is read from its archive is the archive's entry's.
        if (S_ISDIR(st->st_mode) && level_of(parent + "/" + filename) != nullptr) {
            continue;
        }

        return 0;
    }
}

int pak_dirclose(struct _reent* r, DIR_ITER* dir) {
    // A folder of an archive has nothing to close.
    {
        std::lock_guard lock(g_mutex);

        if (g_folders.erase(dir) != 0) {
            static_cast<PakFolder*>(dir->dirStruct)->~PakFolder();
            return 0;
        }

        g_listings.erase(dir);
    }

    return g_card->dirclose_r(r, dir);
}

int pak_fchmod(struct _reent* r, void* fd, mode_t mode) {
    // An archive's file is read only.
    if (own_file(fd)) {
        r->_errno = EROFS;
        return -1;
    }

    return g_card->fchmod_r ? g_card->fchmod_r(r, fd, mode) : (r->_errno = ENOSYS, -1);
}

long pak_fpathconf(struct _reent* r, void* fd, int name) {
    // Nothing to say about an archive's file.
    if (own_file(fd)) {
        r->_errno = EINVAL;
        return -1;
    }

    return g_card->fpathconf_r ? g_card->fpathconf_r(r, fd, name) : (r->_errno = ENOSYS, -1);
}

}  // namespace

// Puts the wrapper in the card's device's place, once; a card without levels' archives costs a
// lookup per level folder.
extern "C" void openrac_switch2_mount_paks(void) {
    static bool done = false;

    if (done) {
        return;
    }

    done = true;
    g_card = GetDeviceOpTab("sdmc");
    g_fs = fsdevGetDeviceFileSystem("sdmc");

    // Without the card's device there is nothing to wrap.
    if (g_card == nullptr || g_fs == nullptr) {
        openrac_switch2_trace("paks: no card device, archives not read");
        return;
    }

    g_parents = {
        {card_path(OPENRAC_S2_HOME "/data/port"), true},
        {card_path(OPENRAC_S2_HOME "/maps/port"), false},
        {card_path(OPENRAC_S2_HOME "/maps/packs"), false},
        {card_path(OPENRAC_S2_HOME "/maps/uya/port"), false},
        {card_path(OPENRAC_S2_HOME "/maps/uya/packs"), false},
        {card_path(OPENRAC_S2_HOME "/uya/port"), false},
        {card_path(OPENRAC_S2_HOME "/uya/packs"), false},
    };
    g_device = *g_card;
    g_device.structSize = g_card->structSize > sizeof(PakFile) ? g_card->structSize : sizeof(PakFile);
    g_device.dirStateSize = g_card->dirStateSize > sizeof(PakFolder) ? g_card->dirStateSize : sizeof(PakFolder);
    g_device.open_r = pak_open;
    g_device.close_r = pak_close;
    g_device.write_r = pak_write;
    g_device.read_r = pak_read;
    g_device.seek_r = pak_seek;
    g_device.fstat_r = pak_fstat;
    g_device.stat_r = pak_stat;
    g_device.lstat_r = pak_lstat;
    g_device.diropen_r = pak_diropen;
    g_device.dirreset_r = pak_dirreset;
    g_device.dirnext_r = pak_dirnext;
    g_device.dirclose_r = pak_dirclose;
    g_device.ftruncate_r = pak_ftruncate;
    g_device.fsync_r = pak_fsync;
    g_device.fchmod_r = pak_fchmod;
    g_device.fpathconf_r = pak_fpathconf;

    // A device of the same name takes the old one's place.
    const int slot = AddDevice(&g_device);
    openrac_switch2_trace("paks: card device wrapped (slot %d)", slot);
}
