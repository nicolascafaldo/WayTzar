#pragma once

#include <sys/stat.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace waytzar::fs_core {

struct FileEntry {
    std::string name;
    std::filesystem::path full_path;
    bool is_dir{false};
    bool is_symlink{false};
    bool is_hidden{false};
    uint64_t size_bytes{0};
    int64_t mtime_epoch{0};
    mode_t posix_mode{0};
    uid_t uid{0};
    gid_t gid{0};
    std::string owner_name;
    std::string group_name;
    std::string mime_type;
    std::string symlink_target;
    std::vector<std::string> xdg_tags;
};

struct MountPoint {
    std::string device;
    std::string label;
    std::filesystem::path target;
    std::string fs_type;
    std::string udisks_path;
    uint64_t total_bytes{0};
    uint64_t used_bytes{0};
    bool removable{false};
    bool mounted{true};
};

struct UndoRecord {
    enum class Op { Create, Rename, Move, Copy, Trash };
    Op op;
    std::filesystem::path source;
    std::filesystem::path destination;
};

struct BatchRenameRule {
    std::string pattern;     // Supports {name}, {ext}, {n:03}
    std::string find_text;
    std::string replace_text;
    bool lowercase{false};
};

class VirtualFileSystem {
public:
    VirtualFileSystem();
    ~VirtualFileSystem();

    std::vector<FileEntry> list_directory(const std::filesystem::path& dir,
                                          bool show_hidden) const;
    std::vector<MountPoint> list_mounts() const;
    bool mount_device(const MountPoint& mp, std::filesystem::path& out_target, std::string& err) const;
    bool unmount_device(const MountPoint& mp, std::string& err) const;

    // Live inotify directory change monitoring
    int inotify_fd() const { return inotify_fd_; }
    void watch_directory(const std::filesystem::path& dir);
    bool drain_watch_events();

    // File operations with undo history
    bool create_directory(const std::filesystem::path& path, std::string& err);
    bool rename_entry(const std::filesystem::path& from, const std::filesystem::path& to, std::string& err);
    bool copy_entry(const std::filesystem::path& from, const std::filesystem::path& to, std::string& err);
    bool move_entry(const std::filesystem::path& from, const std::filesystem::path& to, std::string& err);
    bool set_permissions(const std::filesystem::path& path, mode_t mode, std::string& err);
    bool batch_rename(const std::vector<std::filesystem::path>& files,
                      const BatchRenameRule& rule, std::string& err);

    bool can_undo() const { return !undo_stack_.empty(); }
    bool undo(std::string& err);

    static std::string format_mode(mode_t mode, bool is_dir, bool is_symlink);

private:
    int inotify_fd_{-1};
    int current_wd_{-1};
    std::vector<UndoRecord> undo_stack_;
};

}  // namespace waytzar::fs_core
