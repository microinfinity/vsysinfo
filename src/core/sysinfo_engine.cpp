/// @file sysinfo_engine.cpp
/// @brief Pure C++20 Sovereign System Information Engine Implementation for VAXP OS.

#include "sysinfo_engine.hpp"

#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <sys/utsname.h>
#include <sys/statvfs.h>
#include <mntent.h>
#include <dirent.h>
#include <unistd.h>

namespace vsysinfo {

namespace {

std::string trim(const std::string& str) {
    auto start = str.find_first_not_of(" \t\r\n\"");
    if (start == std::string::npos) return "";
    auto end = str.find_last_not_of(" \t\r\n\"");
    return str.substr(start, end - start + 1);
}

std::string readSysfsFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return "Unknown";
    std::string line;
    if (std::getline(file, line)) {
        return trim(line);
    }
    return "Unknown";
}

} // namespace

OsInfo SysInfoEngine::getOsInfo() {
    OsInfo info;

    // OS Pretty Name
    std::ifstream os_rel("/etc/os-release");
    if (os_rel.is_open()) {
        std::string line;
        while (std::getline(os_rel, line)) {
            if (line.rfind("PRETTY_NAME=", 0) == 0) {
                info.os_name = trim(line.substr(12));
                break;
            }
        }
    }
    if (info.os_name.empty()) {
        info.os_name = "VAXP OS";
    }

    // Kernel & OS Type
    struct utsname u_buf;
    if (uname(&u_buf) == 0) {
        info.kernel_version = u_buf.release;
        info.os_type = u_buf.machine;
    } else {
        info.kernel_version = "Unknown";
        info.os_type = "x86_64";
    }

    // Computer Model
    std::string vendor = readSysfsFile("/sys/class/dmi/id/sys_vendor");
    std::string product = readSysfsFile("/sys/class/dmi/id/product_name");
    if (vendor != "Unknown" && product != "Unknown") {
        info.computer_model = vendor + " " + product;
    } else if (product != "Unknown") {
        info.computer_model = product;
    } else {
        info.computer_model = "VAXP Sovereign Machine";
    }

    // Shell
    const char* shell_env = std::getenv("SHELL");
    if (shell_env) {
        std::string s = shell_env;
        auto pos = s.find_last_of('/');
        info.shell_type = (pos != std::string::npos) ? s.substr(pos + 1) : s;
    } else {
        info.shell_type = "bash";
    }

    // Desktop Environment
    const char* de = std::getenv("XDG_CURRENT_DESKTOP");
    if (!de) de = std::getenv("DESKTOP_SESSION");
    info.desktop_env = de ? de : "aether";

    // Window Manager / Compositor
    const char* wm = std::getenv("XDG_SESSION_DESKTOP");
    if (!wm) wm = std::getenv("XDG_CURRENT_DESKTOP");
    info.window_manager = wm ? wm : "aether";

    // Aggregates
    auto mem = getMemInfo();
    info.total_ram_gb = mem.total_gb;

    auto mounts = getStorageMounts();
    for (const auto& m : mounts) {
        info.total_disk_gb += m.total_gb;
    }

    auto gpus = getGpuInfo();
    for (const auto& g : gpus) {
        info.gpu_names.push_back(g.name);
    }

    return info;
}

CpuInfo SysInfoEngine::getCpuInfo(bool dynamic_only, int num_logical_cores) {
    CpuInfo info;

    if (!dynamic_only) {
        std::ifstream cpuinfo("/proc/cpuinfo");
        if (cpuinfo.is_open()) {
            std::string line;
            int log_count = 0;
            while (std::getline(cpuinfo, line)) {
                if (line.rfind("processor", 0) == 0) {
                    log_count++;
                } else if (line.rfind("vendor_id", 0) == 0 && info.vendor_id.empty()) {
                    auto sep = line.find(':');
                    if (sep != std::string::npos) info.vendor_id = trim(line.substr(sep + 1));
                } else if (line.rfind("model name", 0) == 0 && info.model_name.empty()) {
                    auto sep = line.find(':');
                    if (sep != std::string::npos) info.model_name = trim(line.substr(sep + 1));
                } else if (line.rfind("cpu cores", 0) == 0 && info.physical_cores == 0) {
                    auto sep = line.find(':');
                    if (sep != std::string::npos) {
                        try { info.physical_cores = std::stoi(trim(line.substr(sep + 1))); } catch (...) {}
                    }
                } else if (line.rfind("cache size", 0) == 0 && info.cache_size_kb == 0) {
                    auto sep = line.find(':');
                    if (sep != std::string::npos) {
                        try {
                            std::string s = trim(line.substr(sep + 1));
                            info.cache_size_kb = std::stoi(s);
                        } catch (...) {}
                    }
                }
            }
            info.logical_cores = log_count;
            if (info.physical_cores == 0) info.physical_cores = log_count;
        }
    } else {
        info.logical_cores = num_logical_cores;
    }

    // Dynamic Frequencies
    int cores_to_read = info.logical_cores > 0 ? info.logical_cores : 128;
    for (int i = 0; i < cores_to_read; ++i) {
        std::string path = "/sys/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq/scaling_cur_freq";
        std::ifstream f(path);
        if (f.is_open()) {
            long freq_khz = 0;
            if (f >> freq_khz) {
                info.current_freq_mhz.push_back(freq_khz / 1000.0);
            } else {
                info.current_freq_mhz.push_back(0.0);
            }
        } else {
            // Fallback for systems without scaling_cur_freq: read cpuinfo cpu MHz
            info.current_freq_mhz.push_back(0.0);
        }
    }

    // If cpufreq didn't yield values, parse cpu MHz from /proc/cpuinfo
    bool all_zero = std::all_of(info.current_freq_mhz.begin(), info.current_freq_mhz.end(), [](double v) { return v == 0.0; });
    if (all_zero) {
        info.current_freq_mhz.clear();
        std::ifstream cpuinfo("/proc/cpuinfo");
        if (cpuinfo.is_open()) {
            std::string line;
            while (std::getline(cpuinfo, line)) {
                if (line.rfind("cpu MHz", 0) == 0) {
                    auto sep = line.find(':');
                    if (sep != std::string::npos) {
                        try {
                            info.current_freq_mhz.push_back(std::stod(trim(line.substr(sep + 1))));
                        } catch (...) {
                            info.current_freq_mhz.push_back(0.0);
                        }
                    }
                }
            }
        }
    }

    return info;
}

MemInfo SysInfoEngine::getMemInfo() {
    MemInfo info;
    std::ifstream meminfo("/proc/meminfo");
    if (!meminfo.is_open()) return info;

    std::string line;
    long mem_total = 0, mem_free = 0, mem_available = 0, buffers = 0, cached = 0;
    long swap_total = 0, swap_free = 0;

    while (std::getline(meminfo, line)) {
        std::istringstream iss(line);
        std::string key;
        long val = 0;
        if (iss >> key >> val) {
            if (key == "MemTotal:") mem_total = val;
            else if (key == "MemFree:") mem_free = val;
            else if (key == "MemAvailable:") mem_available = val;
            else if (key == "Buffers:") buffers = val;
            else if (key == "Cached:") cached = val;
            else if (key == "SwapTotal:") swap_total = val;
            else if (key == "SwapFree:") swap_free = val;
        }
    }

    const double kb_to_gb = 1024.0 * 1024.0;
    info.total_gb = mem_total / kb_to_gb;
    info.free_gb = mem_free / kb_to_gb;

    if (mem_available > 0) {
        info.available_gb = mem_available / kb_to_gb;
        info.used_gb = info.total_gb - info.available_gb;
    } else {
        long used = mem_total - mem_free - buffers - cached;
        info.used_gb = used / kb_to_gb;
        info.available_gb = (mem_free + buffers + cached) / kb_to_gb;
    }

    if (info.total_gb > 0.0) {
        info.used_percent = std::clamp((info.used_gb / info.total_gb) * 100.0, 0.0, 100.0);
    }

    info.swap_total_gb = swap_total / kb_to_gb;
    info.swap_free_gb = swap_free / kb_to_gb;
    info.swap_used_gb = std::max(0.0, (swap_total - swap_free) / kb_to_gb);
    if (info.swap_total_gb > 0.0) {
        info.swap_used_percent = std::clamp((info.swap_used_gb / info.swap_total_gb) * 100.0, 0.0, 100.0);
    }

    return info;
}

MoboInfo SysInfoEngine::getMoboInfo() {
    MoboInfo info;
    info.vendor = readSysfsFile("/sys/class/dmi/id/board_vendor");
    info.name = readSysfsFile("/sys/class/dmi/id/board_name");
    info.version = readSysfsFile("/sys/class/dmi/id/board_version");
    info.bios_vendor = readSysfsFile("/sys/class/dmi/id/bios_vendor");
    info.bios_version = readSysfsFile("/sys/class/dmi/id/bios_version");
    info.bios_date = readSysfsFile("/sys/class/dmi/id/bios_date");
    return info;
}

std::vector<GpuDevice> SysInfoEngine::getGpuInfo() {
    std::vector<GpuDevice> list;
    FILE* fp = popen("lspci -v 2>/dev/null", "r");
    if (!fp) return list;

    char line[512];
    GpuDevice current_device;
    bool in_gpu = false;

    while (fgets(line, sizeof(line), fp)) {
        if (line[0] != '\t' && line[0] != ' ') {
            if (in_gpu) {
                list.push_back(current_device);
                current_device = GpuDevice{};
                in_gpu = false;
            }

            if (strstr(line, "VGA compatible controller") ||
                strstr(line, "3D controller") ||
                strstr(line, "Display controller")) {
                in_gpu = true;
                char* colon = strchr(line, ':');
                if (colon) {
                    colon = strchr(colon + 1, ':');
                    if (colon) {
                        colon++;
                        while (*colon == ' ') colon++;
                        colon[strcspn(colon, "\r\n")] = '\0';
                        char* rev = strstr(colon, " (rev");
                        if (rev) *rev = '\0';
                        current_device.name = colon;
                    }
                }
            }
        } else if (in_gpu) {
            char* size_ptr = strstr(line, "[size=");
            if (size_ptr && strstr(line, "prefetchable")) {
                size_ptr += 6;
                long amount = 0;
                char unit = 0;
                if (sscanf(size_ptr, "%ld%c", &amount, &unit) == 2) {
                    if (unit == 'M') current_device.vram_mb += amount;
                    else if (unit == 'G') current_device.vram_mb += amount * 1024;
                    else if (unit == 'K') current_device.vram_mb += amount / 1024;
                }
            }
        }
    }

    if (in_gpu && !current_device.name.empty()) {
        list.push_back(current_device);
    }

    pclose(fp);
    return list;
}

std::vector<SensorReading> SysInfoEngine::getSensorReadings() {
    std::vector<SensorReading> readings;
    DIR* dir = opendir("/sys/class/hwmon");
    if (!dir) return readings;

    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_name[0] == '.') continue;

        std::string base = std::string("/sys/class/hwmon/") + ent->d_name + "/";

        for (int i = 1; i <= 8; ++i) {
            std::string temp_path = base + "temp" + std::to_string(i) + "_input";
            std::ifstream temp_file(temp_path);
            if (!temp_file.is_open()) continue;

            long temp_milli = 0;
            if (temp_file >> temp_milli) {
                std::string label;
                std::string label_path = base + "temp" + std::to_string(i) + "_label";
                std::ifstream label_file(label_path);
                if (label_file.is_open()) {
                    std::getline(label_file, label);
                    label = trim(label);
                }

                if (label.empty()) {
                    std::string name_path = base + "name";
                    std::ifstream name_file(name_path);
                    if (name_file.is_open()) {
                        std::getline(name_file, label);
                        label = trim(label) + " " + std::to_string(i);
                    } else {
                        label = "Sensor " + std::to_string(i);
                    }
                }

                SensorReading reading;
                reading.label = label;
                reading.temp_celsius = temp_milli / 1000.0;
                readings.push_back(reading);
            }
        }
    }
    closedir(dir);
    return readings;
}

std::vector<StorageMount> SysInfoEngine::getStorageMounts() {
    std::vector<StorageMount> mounts;
    FILE* fp = setmntent("/etc/mtab", "r");
    if (!fp) {
        fp = setmntent("/proc/mounts", "r");
    }
    if (!fp) return mounts;

    struct mntent* ent = nullptr;
    std::vector<std::string> seen_mounts;

    while ((ent = getmntent(fp)) != nullptr && mounts.size() < 12) {
        if (strncmp(ent->mnt_fsname, "/dev/", 5) == 0) {
            std::string dir = ent->mnt_dir;
            if (std::find(seen_mounts.begin(), seen_mounts.end(), dir) != seen_mounts.end()) {
                continue;
            }
            seen_mounts.push_back(dir);

            struct statvfs stat{};
            if (statvfs(ent->mnt_dir, &stat) == 0) {
                double block_size = stat.f_frsize;
                const double bytes_to_gb = 1024.0 * 1024.0 * 1024.0;
                double total = (stat.f_blocks * block_size) / bytes_to_gb;
                double free = (stat.f_bfree * block_size) / bytes_to_gb;
                double used = total - free;

                if (total > 0.0) {
                    StorageMount m;
                    m.mount_point = dir;
                    m.total_gb = total;
                    m.free_gb = free;
                    m.used_gb = used;
                    m.percentage_used = std::clamp((used / total) * 100.0, 0.0, 100.0);
                    mounts.push_back(m);
                }
            }
        }
    }
    endmntent(fp);
    return mounts;
}

std::string SysInfoEngine::findLogoPath() {
    const std::vector<std::string> candidates = {
        "/usr/share/vsysinfo/logo.png",
        "logo.png",
        "../logo.png",
        "ports/vsysinfo/logo.png",
        "/home/x/enki/ports/vsysinfo/logo.png"
    };

    for (const auto& path : candidates) {
        if (access(path.c_str(), R_OK) == 0) {
            return path;
        }
    }
    return "";
}

} // namespace vsysinfo
