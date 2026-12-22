#include "waytzar/vfs.hpp"

#include <grp.h>
#include <pwd.h>
#include <sys/inotify.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace waytzar::fs_core {

namespace fs = std::filesystem;

VirtualFileSystem::VirtualFileSystem() {
    inotify_fd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
}

VirtualFileSystem::~VirtualFileSystem() {
    if (inotify_fd_ >= 0) close(inotify_fd_);
}

std::vector<FileEntry> VirtualFileSystem::list_directory(const fs::path& dir,
                                                         bool show_hidden) const {
    std::vector<FileEntry> entries;
    std::error_code ec;
    for (const auto& dirent : fs::directory_iterator(dir, ec)) {
        const std::string name = dirent.path().filename().string();
        const bool hidden = !name.empty() && name[0] == '.';
        if (hidden && !show_hidden) continue;

        struct stat st{};
        if (lstat(dirent.path().c_str(), &st) != 0) continue;

        FileEntry e;
        e.name = name;
        e.full_path = dirent.path();
        e.is_symlink = S_ISLNK(st.st_mode);
        e.is_dir = S_ISDIR(st.st_mode);
        e.is_hidden = hidden;
        e.size_bytes = static_cast<uint64_t>(st.st_size);
        e.mtime_epoch = static_cast<int64_t>(st.st_mtime);
        e.posix_mode = st.st_mode & 07777;
        e.uid = st.st_uid;
        e.gid = st.st_gid;

        if (const passwd* pw = getpwuid(st.st_uid)) e.owner_name = pw->pw_name;
        if (const group* gr = getgrgid(st.st_gid)) e.group_name = gr->gr_name;

        if (e.is_symlink) {
            e.symlink_target = fs::read_symlink(dirent.path(), ec).string();
            struct stat target_st{};
            if (stat(dirent.path().c_str(), &target_st) == 0 && S_ISDIR(target_st.st_mode)) {
                e.is_dir = true;
            }
        }
        entries.push_back(std::move(e));
    }
    return entries;
}

std::vector<MountPoint> VirtualFileSystem::list_mounts() const {
    std::vector<MountPoint> mounts;
    std::ifstream in("/proc/mounts");
    std::string dev, target, fstype, opts;
    while (in >> dev >> target >> fstype >> opts) {
        std::string rest;
        std::getline(in, rest);
        if (dev.rfind("/dev/", 0) != 0 && fstype != "cifs" && fstype != "nfs" && fstype != "fuse.sshfs") {
            continue;
        }
        struct statvfs vfs{};
        if (statvfs(target.c_str(), &vfs) != 0) continue;
        const uint64_t total = static_cast<uint64_t>(vfs.f_blocks) * vfs.f_frsize;
        const uint64_t avail = static_cast<uint64_t>(vfs.f_bavail) * vfs.f_frsize;
        mounts.push_back({
            .device = dev,
            .target = target,
            .fs_type = fstype,
            .total_bytes = total,
            .used_bytes = total > avail ? total - avail : 0,
            .removable = target.rfind("/run/media/", 0) == 0 || target.rfind("/media/", 0) == 0,
        });
    }
    return mounts;
}

void VirtualFileSystem::watch_directory(const fs::path& dir) {
    if (inotify_fd_ < 0) return;
    if (current_wd_ >= 0) {
        inotify_rm_watch(inotify_fd_, current_wd_);
        current_wd_ = -1;
    }
    current_wd_ = inotify_add_watch(
        inotify_fd_, dir.c_str(),
        IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ATTRIB | IN_MODIFY);
}

bool VirtualFileSystem::drain_watch_events() {
    if (inotify_fd_ < 0) return false;
    alignas(struct inotify_event) char buf[4096];
    bool had_events = false;
    while (read(inotify_fd_, buf, sizeof(buf)) > 0) {
        had_events = true;
    }
    return had_events;
}

bool VirtualFileSystem::create_directory(const fs::path& path, std::string& err) {
    std::error_code ec;
    const bool ok = fs::create_directories(path, ec);
    if (ec) { err = ec.message(); return false; }
    if (ok) undo_stack_.push_back({UndoRecord::Op::Create, path, {}});
    return ok;
}

bool VirtualFileSystem::rename_entry(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::rename(from, to, ec);
    if (ec) { err = ec.message(); return false; }
    undo_stack_.push_back({UndoRecord::Op::Rename, from, to});
    return true;
}

bool VirtualFileSystem::copy_entry(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) { err = ec.message(); return false; }
    undo_stack_.push_back({UndoRecord::Op::Copy, from, to});
    return true;
}

bool VirtualFileSystem::move_entry(const fs::path& from, const fs::path& to, std::string& err) {
    std::error_code ec;
    fs::rename(from, to, ec);
    if (ec) {
        if (!copy_entry(from, to, err)) return false;
        fs::remove_all(from, ec);
    }
    undo_stack_.push_back({UndoRecord::Op::Move, from, to});
    return true;
}

bool VirtualFileSystem::set_permissions(const fs::path& path, mode_t mode, std::string& err) {
    if (chmod(path.c_str(), mode) != 0) {
        err = "chmod failed";
        return false;
    }
    return true;
}

bool VirtualFileSystem::batch_rename(const std::vector<fs::path>& files,
                                     const BatchRenameRule& rule, std::string& err) {
    for (size_t idx = 0; idx < files.size(); ++idx) {
        const fs::path& src = files[idx];
        std::string stem = src.stem().string();
        const std::string ext = src.extension().string();

        if (!rule.find_text.empty()) {
            size_t pos = 0;
            while ((pos = stem.find(rule.find_text, pos)) != std::string::npos) {
                stem.replace(pos, rule.find_text.size(), rule.replace_text);
                pos += rule.replace_text.size();
            }
        }

        std::string out_name = rule.pattern.empty() ? (stem + ext) : rule.pattern;
        auto replace_token = [&](const std::string& tok, const std::string& val) {
            size_t p = 0;
            while ((p = out_name.find(tok, p)) != std::string::npos) {
                out_name.replace(p, tok.size(), val);
                p += val.size();
            }
        };

        std::ostringstream num;
        num << std::setw(3) << std::setfill('0') << (idx + 1);
        replace_token("{name}", stem);
        replace_token("{ext}", ext);
        replace_token("{n:03}", num.str());

        if (rule.lowercase) {
            std::transform(out_name.begin(), out_name.end(), out_name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        }

        if (!rename_entry(src, src.parent_path() / out_name, err)) return false;
    }
    return true;
}

bool VirtualFileSystem::undo(std::string& err) {
    if (undo_stack_.empty()) return false;
    const UndoRecord rec = undo_stack_.back();
    undo_stack_.pop_back();
    std::error_code ec;
    switch (rec.op) {
        case UndoRecord::Op::Rename:
        case UndoRecord::Op::Move:
            fs::rename(rec.destination, rec.source, ec);
            break;
        case UndoRecord::Op::Create:
        case UndoRecord::Op::Copy:
            fs::remove_all(rec.destination.empty() ? rec.source : rec.destination, ec);
            break;
        case UndoRecord::Op::Trash:
            break;
    }
    if (ec) { err = ec.message(); return false; }
    return true;
}

std::string VirtualFileSystem::format_mode(mode_t mode, bool is_dir, bool is_symlink) {
    std::string s(10, '-');
    s[0] = is_symlink ? 'l' : (is_dir ? 'd' : '-');
    constexpr mode_t bits[9] = {
        S_IRUSR, S_IWUSR, S_IXUSR,
        S_IRGRP, S_IWGRP, S_IXGRP,
        S_IROTH, S_IWOTH, S_IXOTH,
    };
    constexpr char chars[9] = {'r', 'w', 'x', 'r', 'w', 'x', 'r', 'w', 'x'};
    for (int i = 0; i < 9; ++i) {
        if (mode & bits[i]) s[i + 1] = chars[i];
    }
    return s;
}

}  // namespace waytzar::fs_core
