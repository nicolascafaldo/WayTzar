#include "waytzar/vfs.hpp"

#include <dbus/dbus.h>
#include <grp.h>
#include <pwd.h>
#include <sys/inotify.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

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

namespace {

std::string unescape_proc_mounts(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 3 < raw.size() &&
            raw[i + 1] >= '0' && raw[i + 1] <= '7' &&
            raw[i + 2] >= '0' && raw[i + 2] <= '7' &&
            raw[i + 3] >= '0' && raw[i + 3] <= '7') {
            const int val = (raw[i + 1] - '0') * 64 + (raw[i + 2] - '0') * 8 + (raw[i + 3] - '0');
            out.push_back(static_cast<char>(val));
            i += 3;
        } else {
            out.push_back(raw[i]);
        }
    }
    return out;
}

std::string canonical_dev_path(const std::string& dev) {
    if (dev.rfind("/dev/", 0) != 0) return dev;
    std::error_code ec;
    const fs::path canon = fs::weakly_canonical(dev, ec);
    return ec ? dev : canon.string();
}

bool starts_with(const std::string& s, const char* prefix) {
    const size_t n = std::strlen(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

bool is_ignored_device(const std::string& dev) {
    return starts_with(dev, "/dev/loop") ||
           starts_with(dev, "/dev/zram") ||
           starts_with(dev, "/dev/ram");
}

bool is_ignored_mount_target(const std::string& target) {
    if (target.empty()) return true;
    if (target == "/") return false;
    return target == "/boot" || starts_with(target, "/boot/") ||
           target == "/tmp" || starts_with(target, "/tmp/") ||
           starts_with(target, "/var/") ||
           starts_with(target, "/snap/") ||
           starts_with(target, "/sys/") || target == "/sys" ||
           starts_with(target, "/proc/") || target == "/proc" ||
           starts_with(target, "/dev/") || target == "/dev" ||
           starts_with(target, "/etc/") || target == "/etc" ||
           starts_with(target, "/usr/") || target == "/usr" ||
           starts_with(target, "/opt/") ||
           starts_with(target, "/run/credentials") ||
           starts_with(target, "/run/lock") ||
           starts_with(target, "/run/initramfs") ||
           starts_with(target, "/run/snapd");
}

bool is_accepted_non_dev_fstype(const std::string& fstype) {
    return fstype == "cifs" || fstype == "smb3" ||
           fstype == "nfs" || fstype == "nfs4" ||
           fstype == "fuse.sshfs" || fstype == "fuse.rclone" ||
           fstype == "fuse.mergerfs" || fstype == "fuse.gvfsd-fuse" ||
           fstype == "fuseblk" || fstype == "zfs" ||
           fstype == "9p" || fstype == "virtiofs";
}

bool fill_statvfs(const fs::path& target, uint64_t& total_out, uint64_t& used_out) {
    struct statvfs vfs{};
    if (statvfs(target.c_str(), &vfs) != 0) return false;
    const uint64_t total = static_cast<uint64_t>(vfs.f_blocks) * vfs.f_frsize;
    const uint64_t avail = static_cast<uint64_t>(vfs.f_bavail) * vfs.f_frsize;
    total_out = total;
    used_out = total > avail ? total - avail : 0;
    return true;
}

std::string read_dbus_byte_array(DBusMessageIter* iter) {
    if (dbus_message_iter_get_arg_type(iter) != DBUS_TYPE_ARRAY) return {};
    DBusMessageIter arr;
    dbus_message_iter_recurse(iter, &arr);
    std::string out;
    while (dbus_message_iter_get_arg_type(&arr) == DBUS_TYPE_BYTE) {
        unsigned char b = 0;
        dbus_message_iter_get_basic(&arr, &b);
        if (b == '\0') break;
        out.push_back(static_cast<char>(b));
        if (!dbus_message_iter_next(&arr)) break;
    }
    return out;
}

struct UDisksDriveInfo {
    bool removable{false};
    bool ejectable{false};
    std::string model;
    std::string connection_bus;
};

struct UDisksBlockInfo {
    std::string object_path;
    std::string device;
    std::string preferred_device;
    std::string id_usage;
    std::string id_type;
    std::string id_label;
    std::string hint_name;
    std::string drive_path;
    uint64_t size{0};
    bool hint_ignore{false};
    bool hint_system{true};
    bool has_filesystem{false};
    std::vector<std::string> mount_points;
};

bool query_udisks2_devices(std::vector<MountPoint>& out_mounts) {
    DBusError err;
    dbus_error_init(&err);
    DBusConnection* conn = dbus_bus_get(DBUS_BUS_SYSTEM, &err);
    if (!conn || dbus_error_is_set(&err)) {
        dbus_error_free(&err);
        if (conn) dbus_connection_unref(conn);
        return false;
    }

    DBusMessage* msg = dbus_message_new_method_call(
        "org.freedesktop.UDisks2",
        "/org/freedesktop/UDisks2",
        "org.freedesktop.DBus.ObjectManager",
        "GetManagedObjects");
    if (!msg) {
        dbus_connection_unref(conn);
        return false;
    }

    DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, 500, &err);
    dbus_message_unref(msg);
    if (!reply || dbus_error_is_set(&err)) {
        dbus_error_free(&err);
        if (reply) dbus_message_unref(reply);
        dbus_connection_unref(conn);
        return false;
    }
    dbus_error_free(&err);

    std::unordered_map<std::string, UDisksDriveInfo> drives;
    std::vector<UDisksBlockInfo> blocks;

    DBusMessageIter root;
    if (dbus_message_iter_init(reply, &root) &&
        dbus_message_iter_get_arg_type(&root) == DBUS_TYPE_ARRAY) {
        DBusMessageIter obj_dict;
        dbus_message_iter_recurse(&root, &obj_dict);
        while (dbus_message_iter_get_arg_type(&obj_dict) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter obj_entry;
            dbus_message_iter_recurse(&obj_dict, &obj_entry);
            if (dbus_message_iter_get_arg_type(&obj_entry) == DBUS_TYPE_OBJECT_PATH) {
                const char* obj_path_c = nullptr;
                dbus_message_iter_get_basic(&obj_entry, &obj_path_c);
                const std::string obj_path = obj_path_c ? obj_path_c : "";

                if (dbus_message_iter_next(&obj_entry) &&
                    dbus_message_iter_get_arg_type(&obj_entry) == DBUS_TYPE_ARRAY) {
                    UDisksBlockInfo blk;
                    blk.object_path = obj_path;
                    bool is_block = false;
                    bool is_drive = false;
                    UDisksDriveInfo drv;

                    DBusMessageIter iface_dict;
                    dbus_message_iter_recurse(&obj_entry, &iface_dict);
                    while (dbus_message_iter_get_arg_type(&iface_dict) == DBUS_TYPE_DICT_ENTRY) {
                        DBusMessageIter iface_entry;
                        dbus_message_iter_recurse(&iface_dict, &iface_entry);
                        const char* iface_c = nullptr;
                        if (dbus_message_iter_get_arg_type(&iface_entry) == DBUS_TYPE_STRING) {
                            dbus_message_iter_get_basic(&iface_entry, &iface_c);
                        }
                        const std::string iface = iface_c ? iface_c : "";

                        if (dbus_message_iter_next(&iface_entry) &&
                            dbus_message_iter_get_arg_type(&iface_entry) == DBUS_TYPE_ARRAY) {
                            const bool want_block = (iface == "org.freedesktop.UDisks2.Block");
                            const bool want_fs = (iface == "org.freedesktop.UDisks2.Filesystem");
                            const bool want_drive = (iface == "org.freedesktop.UDisks2.Drive");
                            if (want_block) is_block = true;
                            if (want_fs) blk.has_filesystem = true;
                            if (want_drive) is_drive = true;

                            if (want_block || want_fs || want_drive) {
                                DBusMessageIter prop_dict;
                                dbus_message_iter_recurse(&iface_entry, &prop_dict);
                                while (dbus_message_iter_get_arg_type(&prop_dict) == DBUS_TYPE_DICT_ENTRY) {
                                    DBusMessageIter prop_entry;
                                    dbus_message_iter_recurse(&prop_dict, &prop_entry);
                                    const char* key_c = nullptr;
                                    if (dbus_message_iter_get_arg_type(&prop_entry) == DBUS_TYPE_STRING) {
                                        dbus_message_iter_get_basic(&prop_entry, &key_c);
                                    }
                                    const std::string key = key_c ? key_c : "";

                                    if (dbus_message_iter_next(&prop_entry) &&
                                        dbus_message_iter_get_arg_type(&prop_entry) == DBUS_TYPE_VARIANT) {
                                        DBusMessageIter val;
                                        dbus_message_iter_recurse(&prop_entry, &val);
                                        const int vtype = dbus_message_iter_get_arg_type(&val);

                                        if (want_block) {
                                            if (key == "Device" && vtype == DBUS_TYPE_ARRAY) {
                                                blk.device = read_dbus_byte_array(&val);
                                            } else if (key == "PreferredDevice" && vtype == DBUS_TYPE_ARRAY) {
                                                blk.preferred_device = read_dbus_byte_array(&val);
                                            } else if (key == "IdUsage" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) blk.id_usage = s;
                                            } else if (key == "IdType" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) blk.id_type = s;
                                            } else if (key == "IdLabel" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) blk.id_label = s;
                                            } else if (key == "HintName" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) blk.hint_name = s;
                                            } else if (key == "Drive" && vtype == DBUS_TYPE_OBJECT_PATH) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) blk.drive_path = s;
                                            } else if (key == "Size" && vtype == DBUS_TYPE_UINT64) {
                                                dbus_uint64_t sz = 0;
                                                dbus_message_iter_get_basic(&val, &sz);
                                                blk.size = static_cast<uint64_t>(sz);
                                            } else if (key == "HintIgnore" && vtype == DBUS_TYPE_BOOLEAN) {
                                                dbus_bool_t b = FALSE;
                                                dbus_message_iter_get_basic(&val, &b);
                                                blk.hint_ignore = (b != FALSE);
                                            } else if (key == "HintSystem" && vtype == DBUS_TYPE_BOOLEAN) {
                                                dbus_bool_t b = TRUE;
                                                dbus_message_iter_get_basic(&val, &b);
                                                blk.hint_system = (b != FALSE);
                                            }
                                        } else if (want_fs) {
                                            if (key == "MountPoints" && vtype == DBUS_TYPE_ARRAY) {
                                                DBusMessageIter mps;
                                                dbus_message_iter_recurse(&val, &mps);
                                                while (dbus_message_iter_get_arg_type(&mps) == DBUS_TYPE_ARRAY) {
                                                    std::string mp = read_dbus_byte_array(&mps);
                                                    if (!mp.empty()) blk.mount_points.push_back(std::move(mp));
                                                    if (!dbus_message_iter_next(&mps)) break;
                                                }
                                            }
                                        } else if (want_drive) {
                                            if (key == "Removable" && vtype == DBUS_TYPE_BOOLEAN) {
                                                dbus_bool_t b = FALSE;
                                                dbus_message_iter_get_basic(&val, &b);
                                                drv.removable = (b != FALSE);
                                            } else if (key == "Ejectable" && vtype == DBUS_TYPE_BOOLEAN) {
                                                dbus_bool_t b = FALSE;
                                                dbus_message_iter_get_basic(&val, &b);
                                                drv.ejectable = (b != FALSE);
                                            } else if (key == "Model" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) drv.model = s;
                                            } else if (key == "ConnectionBus" && vtype == DBUS_TYPE_STRING) {
                                                const char* s = nullptr;
                                                dbus_message_iter_get_basic(&val, &s);
                                                if (s) drv.connection_bus = s;
                                            }
                                        }
                                    }
                                    if (!dbus_message_iter_next(&prop_dict)) break;
                                }
                            }
                        }
                        if (!dbus_message_iter_next(&iface_dict)) break;
                    }

                    if (is_drive && !obj_path.empty()) {
                        drives[obj_path] = std::move(drv);
                    }
                    if (is_block && blk.has_filesystem) {
                        blocks.push_back(std::move(blk));
                    }
                }
            }
            if (!dbus_message_iter_next(&obj_dict)) break;
        }
    }

    dbus_message_unref(reply);
    dbus_connection_unref(conn);

    for (const auto& blk : blocks) {
        const std::string dev = !blk.preferred_device.empty() ? blk.preferred_device : blk.device;
        if (dev.empty() || is_ignored_device(dev) || is_ignored_device(blk.device)) continue;
        if (blk.id_type == "swap") continue;
        if (blk.id_usage != "filesystem" && blk.mount_points.empty()) continue;

        // Pick best non-ignored mount point if mounted
        std::string chosen_target;
        bool has_root = false;
        bool had_any_mount = !blk.mount_points.empty();
        for (const auto& mp : blk.mount_points) {
            if (mp == "/") {
                chosen_target = "/";
                has_root = true;
                break;
            }
            if (!is_ignored_mount_target(mp) && chosen_target.empty()) {
                chosen_target = mp;
            }
        }
        // If mounted exclusively at ignored system paths (e.g. /boot, /boot/efi), skip it
        if (had_any_mount && chosen_target.empty()) continue;
        if (blk.hint_ignore && !has_root) continue;

        UDisksDriveInfo drv{};
        auto dit = drives.find(blk.drive_path);
        if (dit != drives.end()) drv = dit->second;

        const bool is_mounted = !chosen_target.empty();
        const bool is_removable = !blk.hint_system || drv.removable || drv.ejectable ||
                                  drv.connection_bus == "usb" ||
                                  starts_with(chosen_target, "/run/media/") ||
                                  starts_with(chosen_target, "/media/");

        uint64_t total_bytes = blk.size;
        uint64_t used_bytes = 0;
        if (is_mounted) {
            uint64_t st_total = 0;
            uint64_t st_used = 0;
            if (fill_statvfs(chosen_target, st_total, st_used) && st_total > 0) {
                total_bytes = st_total;
                used_bytes = st_used;
            }
        }

        std::string label;
        if (chosen_target == "/") {
            label = "Root (/)";
        } else if (!blk.hint_name.empty()) {
            label = blk.hint_name;
        } else if (!blk.id_label.empty()) {
            label = blk.id_label;
        } else if (is_mounted && !fs::path(chosen_target).filename().empty()) {
            label = fs::path(chosen_target).filename().string();
        } else if (!drv.model.empty()) {
            label = drv.model;
        } else {
            label = fs::path(dev).filename().string();
        }

        out_mounts.push_back({
            .device = dev,
            .label = std::move(label),
            .target = is_mounted ? fs::path(chosen_target) : fs::path{},
            .fs_type = blk.id_type.empty() ? "fs" : blk.id_type,
            .udisks_path = blk.object_path,
            .total_bytes = total_bytes,
            .used_bytes = used_bytes,
            .removable = is_removable,
            .mounted = is_mounted,
        });
    }
    return true;
}

void scan_sys_block_fallback(std::vector<MountPoint>& mounts,
                             std::unordered_set<std::string>& seen_canon_devs) {
    // Build map of canonical device -> volume label from /dev/disk/by-label
    std::unordered_map<std::string, std::string> labels_by_dev;
    std::error_code ec;
    const fs::path by_label("/dev/disk/by-label");
    if (fs::is_directory(by_label, ec)) {
        for (const auto& entry : fs::directory_iterator(by_label, ec)) {
            const std::string canon = canonical_dev_path(entry.path().string());
            if (!canon.empty()) {
                labels_by_dev[canon] = unescape_proc_mounts(entry.path().filename().string());
            }
        }
    }

    // Enumerate partitions that have a filesystem UUID in /dev/disk/by-uuid
    const fs::path by_uuid("/dev/disk/by-uuid");
    if (!fs::is_directory(by_uuid, ec)) return;
    for (const auto& entry : fs::directory_iterator(by_uuid, ec)) {
        const std::string canon = canonical_dev_path(entry.path().string());
        if (canon.empty() || is_ignored_device(canon)) continue;
        if (seen_canon_devs.count(canon)) continue;

        const std::string dev_name = fs::path(canon).filename().string();
        uint64_t size_bytes = 0;
        bool removable = false;

        // Try reading partition size from /sys/class/block/<dev_name>/size (512-byte sectors)
        {
            std::ifstream sz_in("/sys/class/block/" + dev_name + "/size");
            uint64_t sectors = 0;
            if (sz_in >> sectors) size_bytes = sectors * 512ULL;
        }
        if (size_bytes < 64ULL * 1024ULL * 1024ULL) continue;  // skip tiny boot/reserved partitions

        {
            std::ifstream rem_in("/sys/class/block/" + dev_name + "/removable");
            int rem = 0;
            if (rem_in >> rem) removable = (rem != 0);
        }

        std::string label = dev_name;
        auto lit = labels_by_dev.find(canon);
        if (lit != labels_by_dev.end() && !lit->second.empty()) {
            label = lit->second;
        }

        seen_canon_devs.insert(canon);
        mounts.push_back({
            .device = canon,
            .label = std::move(label),
            .target = {},
            .fs_type = "disk",
            .udisks_path = {},
            .total_bytes = size_bytes,
            .used_bytes = 0,
            .removable = removable,
            .mounted = false,
        });
    }
}

}  // namespace

std::vector<MountPoint> VirtualFileSystem::list_mounts() const {
    std::vector<MountPoint> mounts;
    const bool have_udisks = query_udisks2_devices(mounts);

    std::unordered_map<std::string, size_t> by_canon_dev;
    std::unordered_set<std::string> seen_targets;
    std::unordered_set<std::string> seen_canon_devs;

    for (size_t i = 0; i < mounts.size(); ++i) {
        const std::string canon = canonical_dev_path(mounts[i].device);
        by_canon_dev[canon] = i;
        seen_canon_devs.insert(canon);
        if (mounts[i].mounted && !mounts[i].target.empty()) {
            seen_targets.insert(mounts[i].target.string());
        }
    }

    // Always also inspect /proc/mounts for network shares, ZFS, FUSE, or mounts UDisks2 doesn't track
    std::ifstream in("/proc/mounts");
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream iss(line);
        std::string raw_dev, raw_target, fstype, opts;
        if (!(iss >> raw_dev >> raw_target >> fstype >> opts)) continue;

        const std::string dev = unescape_proc_mounts(raw_dev);
        const std::string target = unescape_proc_mounts(raw_target);

        const bool is_dev = starts_with(dev, "/dev/");
        if (is_dev) {
            if (is_ignored_device(dev)) continue;
        } else if (!is_accepted_non_dev_fstype(fstype)) {
            continue;
        }
        if (is_ignored_mount_target(target)) continue;

        uint64_t total = 0;
        uint64_t used = 0;
        if (!fill_statvfs(target, total, used) || total == 0) continue;

        const std::string canon = is_dev ? canonical_dev_path(dev) : (dev + "@" + target);
        auto it = by_canon_dev.find(canon);
        if (it != by_canon_dev.end()) {
            // Device already known (e.g. from UDisks2 or earlier Btrfs subvolume)
            MountPoint& existing = mounts[it->second];
            if (!existing.mounted) {
                existing.mounted = true;
                existing.target = target;
                existing.total_bytes = total;
                existing.used_bytes = used;
                if (existing.fs_type.empty() || existing.fs_type == "fs") existing.fs_type = fstype;
                if (target == "/") existing.label = "Root (/)";
                seen_targets.insert(target);
            } else if (target == "/" && existing.target != "/") {
                // Prefer "/" over subvolume mounts like "/home" for the same block device
                existing.target = "/";
                existing.label = "Root (/)";
                existing.total_bytes = total;
                existing.used_bytes = used;
                seen_targets.insert("/");
            }
            continue;
        }

        if (!seen_targets.insert(target).second) continue;

        const bool removable = starts_with(target, "/run/media/") || starts_with(target, "/media/");
        const std::string label =
            target == "/" ? "Root (/)"
                          : (fs::path(target).filename().empty() ? target : fs::path(target).filename().string());

        by_canon_dev[canon] = mounts.size();
        seen_canon_devs.insert(canon);
        mounts.push_back({
            .device = dev,
            .label = label,
            .target = target,
            .fs_type = fstype,
            .udisks_path = {},
            .total_bytes = total,
            .used_bytes = used,
            .removable = removable,
            .mounted = true,
        });
    }

    // If UDisks2 is not running, fall back to /dev/disk/by-uuid + /sys/class/block
    if (!have_udisks) {
        scan_sys_block_fallback(mounts, seen_canon_devs);
    }

    // Deterministic, user-friendly ordering: Root -> mounted internal -> mounted removable -> unmounted
    std::stable_sort(mounts.begin(), mounts.end(), [](const MountPoint& a, const MountPoint& b) {
        auto rank = [](const MountPoint& m) -> int {
            if (m.mounted && m.target == "/") return 0;
            if (m.mounted && !m.removable) return 1;
            if (m.mounted && m.removable) return 2;
            return 3;
        };
        const int ra = rank(a);
        const int rb = rank(b);
        if (ra != rb) return ra < rb;
        return a.label < b.label;
    });

    return mounts;
}

bool VirtualFileSystem::mount_device(const MountPoint& mp, fs::path& out_target, std::string& err) const {
    if (mp.mounted && !mp.target.empty()) {
        out_target = mp.target;
        return true;
    }
    if (mp.udisks_path.empty()) {
        err = "Cannot mount " + mp.device + " (UDisks2 unavailable)";
        return false;
    }

    DBusError derr;
    dbus_error_init(&derr);
    DBusConnection* conn = dbus_bus_get(DBUS_BUS_SYSTEM, &derr);
    if (!conn || dbus_error_is_set(&derr)) {
        err = derr.message ? derr.message : "Failed to connect to system D-Bus";
        dbus_error_free(&derr);
        if (conn) dbus_connection_unref(conn);
        return false;
    }

    DBusMessage* msg = dbus_message_new_method_call(
        "org.freedesktop.UDisks2",
        mp.udisks_path.c_str(),
        "org.freedesktop.UDisks2.Filesystem",
        "Mount");
    if (!msg) {
        err = "Failed to allocate D-Bus Mount message";
        dbus_connection_unref(conn);
        return false;
    }

    DBusMessageIter iter, dict;
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "{sv}", &dict);
    dbus_message_iter_close_container(&iter, &dict);

    DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, 15000, &derr);
    dbus_message_unref(msg);
    if (!reply || dbus_error_is_set(&derr)) {
        const std::string err_name = derr.name ? derr.name : "";
        err = derr.message ? derr.message : "UDisks2 Mount failed";
        dbus_error_free(&derr);
        if (reply) dbus_message_unref(reply);
        dbus_connection_unref(conn);

        // If already mounted concurrently, resolve the current mount path
        if (err_name == "org.freedesktop.UDisks2.Error.AlreadyMounted") {
            const std::string canon = canonical_dev_path(mp.device);
            for (const auto& cur : list_mounts()) {
                if (cur.mounted && canonical_dev_path(cur.device) == canon && !cur.target.empty()) {
                    out_target = cur.target;
                    err.clear();
                    return true;
                }
            }
        }
        return false;
    }

    DBusMessageIter riter;
    if (dbus_message_iter_init(reply, &riter) &&
        dbus_message_iter_get_arg_type(&riter) == DBUS_TYPE_STRING) {
        const char* mount_path = nullptr;
        dbus_message_iter_get_basic(&riter, &mount_path);
        if (mount_path && mount_path[0] != '\0') {
            out_target = mount_path;
            dbus_message_unref(reply);
            dbus_connection_unref(conn);
            return true;
        }
    }

    err = "UDisks2 Mount returned no mount path";
    dbus_message_unref(reply);
    dbus_connection_unref(conn);
    return false;
}

bool VirtualFileSystem::unmount_device(const MountPoint& mp, std::string& err) const {
    if (!mp.mounted) return true;
    if (mp.udisks_path.empty()) {
        err = "Cannot unmount " + mp.device + " (UDisks2 unavailable)";
        return false;
    }

    DBusError derr;
    dbus_error_init(&derr);
    DBusConnection* conn = dbus_bus_get(DBUS_BUS_SYSTEM, &derr);
    if (!conn || dbus_error_is_set(&derr)) {
        err = derr.message ? derr.message : "Failed to connect to system D-Bus";
        dbus_error_free(&derr);
        if (conn) dbus_connection_unref(conn);
        return false;
    }

    DBusMessage* msg = dbus_message_new_method_call(
        "org.freedesktop.UDisks2",
        mp.udisks_path.c_str(),
        "org.freedesktop.UDisks2.Filesystem",
        "Unmount");
    if (!msg) {
        err = "Failed to allocate D-Bus Unmount message";
        dbus_connection_unref(conn);
        return false;
    }

    DBusMessageIter iter, dict;
    dbus_message_iter_init_append(msg, &iter);
    dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "{sv}", &dict);
    dbus_message_iter_close_container(&iter, &dict);

    DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, 10000, &derr);
    dbus_message_unref(msg);
    if (!reply || dbus_error_is_set(&derr)) {
        err = derr.message ? derr.message : "UDisks2 Unmount failed";
        dbus_error_free(&derr);
        if (reply) dbus_message_unref(reply);
        dbus_connection_unref(conn);
        return false;
    }

    dbus_message_unref(reply);
    dbus_connection_unref(conn);
    return true;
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
