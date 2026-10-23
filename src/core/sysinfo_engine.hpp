#pragma once
/// @file sysinfo_engine.hpp
/// @brief Pure C++20 Sovereign System Information Engine for VAXP OS.
/// Zero GTK / GNOME / GLib dependencies.

#include <string>
#include <vector>
#include <cstdint>

namespace vsysinfo {

struct OsInfo {
    std::string os_name;
    std::string desktop_env;
    std::string window_manager;
    std::string kernel_version;
    std::string os_type;
    std::string computer_model;
    std::string shell_type;
    double total_ram_gb = 0.0;
    double total_disk_gb = 0.0;
    std::vector<std::string> gpu_names;
};

struct CpuInfo {
    std::string model_name;
    std::string vendor_id;
    int physical_cores = 0;
    int logical_cores = 0;
    int cache_size_kb = 0;
    std::vector<double> current_freq_mhz;
};

struct MemInfo {
    double total_gb = 0.0;
    double used_gb = 0.0;
    double free_gb = 0.0;
    double available_gb = 0.0;
    double used_percent = 0.0;

    double swap_total_gb = 0.0;
    double swap_used_gb = 0.0;
    double swap_free_gb = 0.0;
    double swap_used_percent = 0.0;
};

struct MoboInfo {
    std::string vendor;
    std::string name;
    std::string version;
    std::string bios_vendor;
    std::string bios_version;
    std::string bios_date;
};

struct GpuDevice {
    std::string name;
    long vram_mb = 0;
};

struct SensorReading {
    std::string label;
    double temp_celsius = 0.0;
};

struct StorageMount {
    std::string mount_point;
    double total_gb = 0.0;
    double used_gb = 0.0;
    double free_gb = 0.0;
    double percentage_used = 0.0;
};

class SysInfoEngine {
public:
    static OsInfo getOsInfo();
    static CpuInfo getCpuInfo(bool dynamic_only = false, int num_logical_cores = 0);
    static MemInfo getMemInfo();
    static MoboInfo getMoboInfo();
    static std::vector<GpuDevice> getGpuInfo();
    static std::vector<SensorReading> getSensorReadings();
    static std::vector<StorageMount> getStorageMounts();

    static std::string findLogoPath();
};

} // namespace vsysinfo
