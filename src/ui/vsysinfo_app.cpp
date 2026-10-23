/// @file vsysinfo_app.cpp
/// @brief VAXP Hardware Info (vsysinfo) — ENKI Desktop Reactive App Implementation.
#include "vsysinfo_app.hpp"
#include "../core/sysinfo_engine.hpp"

#include "enki/widgets/window_frame.hpp"
#include "enki/widgets/container.hpp"
#include "enki/widgets/flexbox.hpp"
#include "enki/widgets/text.hpp"
#include "enki/widgets/gesture_detector.hpp"
#include "enki/widgets/scroll_view.hpp"
#include "enki/widgets/image.hpp"

#include <iostream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <atomic>
#include <algorithm>

using namespace enki;
using namespace vsysinfo;

namespace {

std::string formatGigaBytes(double gb) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << gb << " GB";
    return ss.str();
}

std::string formatMegaHz(double mhz) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << mhz << " MHz";
    return ss.str();
}

std::string formatCelsius(double temp) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1) << temp << " °C";
    return ss.str();
}

WidgetPtr buildDivider() {
    return container({
        .color = 0x2238BDF8,
        .width = 100_pct,
        .height = 1_px,
        .margin = StyleInsets::symmetric(14_px, 0_px),
    });
}

WidgetPtr buildSectionHeader(const std::string& title) {
    return container({
        .width = 100_pct,
        .margin = StyleInsets::only(0_px, 0_px, 12_px, 0_px),
        .child = text(title, {
            .color = 0xFFFFFFFF,
            .font_size = 17.0f,
            .font_weight = FontWeight::Bold,
        }),
    });
}

WidgetPtr buildInfoRow(const std::string& label, const std::string& value, Color value_color = 0xFFE2E8F0) {
    return container({
        .width = 100_pct,
        .margin = StyleInsets::symmetric(5_px, 0_px),
        .child = row({
            .justify_content = Justify::SpaceBetween,
            .align_items = Align::Center,
            .width = 100_pct,
            .children = {
                text(label, {
                    .color = 0xFF94A3B8,
                    .font_size = 13.5f,
                    .font_weight = FontWeight::Medium,
                }),
                text(value, {
                    .color = value_color,
                    .font_size = 13.5f,
                    .font_weight = FontWeight::SemiBold,
                }),
            },
        }),
    });
}

WidgetPtr buildProgressBar(double fraction, Color fill_color = 0xFF38BDF8, float height = 8.0f) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    return container({
        .color = 0x25FFFFFF,
        .border_radius = BorderRadius::circular(height / 2.0f),
        .clip_content = true,
        .width = 100_pct,
        .height = StyleValue::point(height),
        .child = row({
            .width = 100_pct,
            .children = {
                container({
                    .color = fill_color,
                    .border_radius = BorderRadius::circular(height / 2.0f),
                    .width = StyleValue::percent(static_cast<float>(fraction * 100.0)),
                    .height = StyleValue::point(height),
                }),
            },
        }),
    });
}

} // namespace

class VSysInfoAppState : public State {
public:
    int current_tab = 0;

    OsInfo os_info;
    CpuInfo cpu_info;
    MemInfo mem_info;
    MoboInfo mobo_info;
    std::vector<GpuDevice> gpus;
    std::vector<SensorReading> sensors;
    std::vector<StorageMount> mounts;
    std::string logo_path;

    std::atomic<bool> timer_running{false};
    std::thread update_thread;

    void initState() override {
        State::initState();

        // Load initial system data
        os_info = SysInfoEngine::getOsInfo();
        cpu_info = SysInfoEngine::getCpuInfo();
        mem_info = SysInfoEngine::getMemInfo();
        mobo_info = SysInfoEngine::getMoboInfo();
        gpus = SysInfoEngine::getGpuInfo();
        sensors = SysInfoEngine::getSensorReadings();
        mounts = SysInfoEngine::getStorageMounts();
        logo_path = SysInfoEngine::findLogoPath();

        // Launch background dynamic metrics polling thread
        timer_running = true;
        update_thread = std::thread([this]() {
            while (timer_running) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1200));
                if (!timer_running) break;

                auto dyn_cpu = SysInfoEngine::getCpuInfo(true, cpu_info.logical_cores);
                auto dyn_mem = SysInfoEngine::getMemInfo();
                auto dyn_sensors = SysInfoEngine::getSensorReadings();
                auto dyn_mounts = SysInfoEngine::getStorageMounts();

                setState([this, dyn_cpu, dyn_mem, dyn_sensors, dyn_mounts]() {
                    cpu_info.current_freq_mhz = dyn_cpu.current_freq_mhz;
                    mem_info = dyn_mem;
                    sensors = dyn_sensors;
                    mounts = dyn_mounts;
                });
            }
        });
    }

    void dispose() override {
        timer_running = false;
        if (update_thread.joinable()) {
            update_thread.join();
        }
        State::dispose();
    }

    WidgetPtr buildTabPill(int index, const std::string& label) {
        bool is_active = (current_tab == index);
        Color bg = is_active ? 0x4D38BDF8 : 0x00000000;
        Color border_c = is_active ? 0x9938BDF8 : 0x00000000;
        Color txt_c = is_active ? 0xFFFFFFFF : 0xFF94A3B8;

        return gestureDetector(GestureDetectorProps{
            .child = container({
                .color = bg,
                .border_radius = BorderRadius::circular(8.0f),
                .border = Border(border_c, 1.0f),
                .padding = StyleInsets::symmetric(7_px, 14_px),
                .margin = StyleInsets::symmetric(0_px, 3_px),
                .child = text(label, {
                    .color = txt_c,
                    .font_size = 13.0f,
                    .font_weight = is_active ? FontWeight::Bold : FontWeight::Medium,
                }),
            }),
            .hit_test_behavior = HitTestBehavior::Opaque,
            .on_tap = [this, index]() {
                setState([this, index]() {
                    current_tab = index;
                });
            },
        });
    }

    WidgetPtr buildTabBar() {
        return row({
            .justify_content = Justify::Center,
            .align_items = Align::Center,
            .children = {
                container({
                    .color = 0x7B000000,
                    .border_radius = BorderRadius::circular(10.0f),
                    .border = Border(0x7B000000, 1.0f),
                    .padding = StyleInsets::all(4_px),
                    .child = row({
                        .align_items = Align::Center,
                        .children = {
                            buildTabPill(0, "System Info"),
                            buildTabPill(1, "Processor"),
                            buildTabPill(2, "Memory"),
                            buildTabPill(3, "Motherboard"),
                            buildTabPill(4, "Sensors"),
                            buildTabPill(5, "Storage"),
                        },
                    }),
                }),
            },
        });
    }

    // ──────────────── Tab 0: System Info ────────────────
    WidgetPtr buildOsInfoTab() {
        std::vector<WidgetPtr> items;

        if (!logo_path.empty()) {
            items.push_back(container({
                .align = Alignment::Center,
                .margin = StyleInsets::only(0_px, 0_px, 14_px, 0_px),
                .child = image({
                    .source_path = logo_path,
                    .width = 90_px,
                    .height = 90_px,
                    .fit = BoxFit::Contain,
                }),
            }));
        }

        items.push_back(buildInfoRow("Distribution", os_info.os_name));
        items.push_back(buildInfoRow("Desktop Environment", os_info.desktop_env));
        items.push_back(buildInfoRow("Composer", os_info.window_manager));
        items.push_back(buildInfoRow("Kernel Version", os_info.kernel_version));
        items.push_back(buildInfoRow("OS Type", os_info.os_type));
        items.push_back(buildInfoRow("Computer Model", os_info.computer_model));
        items.push_back(buildInfoRow("Shell", os_info.shell_type));

        items.push_back(buildDivider());

        items.push_back(buildInfoRow("Total RAM", formatGigaBytes(os_info.total_ram_gb)));
        items.push_back(buildInfoRow("Total Disk Space", formatGigaBytes(os_info.total_disk_gb)));

        if (!os_info.gpu_names.empty()) {
            for (size_t i = 0; i < os_info.gpu_names.size(); ++i) {
                std::string label = (i == 0) ? "Graphics Adapters" : "";
                items.push_back(buildInfoRow(label, os_info.gpu_names[i]));
            }
        } else {
            items.push_back(buildInfoRow("Graphics Adapters", "Integrated Display"));
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 1: Processor ────────────────
    WidgetPtr buildCpuTab() {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Processor (CPU)"));
        items.push_back(buildInfoRow("Model Name", cpu_info.model_name));
        items.push_back(buildInfoRow("Vendor", cpu_info.vendor_id));
        items.push_back(buildInfoRow("Cores", std::to_string(cpu_info.physical_cores) + " Cores / " + std::to_string(cpu_info.logical_cores) + " Threads"));
        items.push_back(buildInfoRow("L3 Cache", std::to_string(cpu_info.cache_size_kb) + " KB"));

        items.push_back(buildDivider());
        items.push_back(buildSectionHeader("Live Frequencies"));

        // Build 2-column grid of core frequencies
        std::vector<WidgetPtr> freq_rows;
        size_t n = cpu_info.current_freq_mhz.size();
        for (size_t i = 0; i < n; i += 2) {
            std::string c1_label = "Core " + std::to_string(i);
            std::string c1_val = formatMegaHz(cpu_info.current_freq_mhz[i]);

            WidgetPtr col1 = container({
                .flex = 1.0f,
                .child = buildInfoRow(c1_label, c1_val, 0xFF38BDF8),
            });

            WidgetPtr col2;
            if (i + 1 < n) {
                std::string c2_label = "Core " + std::to_string(i + 1);
                std::string c2_val = formatMegaHz(cpu_info.current_freq_mhz[i + 1]);
                col2 = container({
                    .margin = StyleInsets::only(0_px, 0_px, 0_px, 20_px),
                    .flex = 1.0f,
                    .child = buildInfoRow(c2_label, c2_val, 0xFF38BDF8),
                });
            } else {
                col2 = container({ .flex = 1.0f });
            }

            freq_rows.push_back(container({
                .width = 100_pct,
                .margin = StyleInsets::symmetric(3_px, 0_px),
                .child = row({
                    .width = 100_pct,
                    .children = { col1, col2 },
                }),
            }));
        }

        for (auto& row_widget : freq_rows) {
            items.push_back(std::move(row_widget));
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 2: Memory ────────────────
    WidgetPtr buildMemTab() {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Memory (RAM)"));
        items.push_back(buildInfoRow("Total RAM", formatGigaBytes(mem_info.total_gb)));
        items.push_back(buildInfoRow("Used RAM", formatGigaBytes(mem_info.used_gb) + " (" + formatGigaBytes(mem_info.available_gb) + " available)"));

        // RAM Usage Progress Bar
        std::ostringstream pct_ss;
        pct_ss << std::fixed << std::setprecision(1) << mem_info.used_percent << "% Used";
        items.push_back(container({
            .align = Alignment::Center,
            .margin = StyleInsets::only(8_px, 0_px, 4_px, 0_px),
            .child = text(pct_ss.str(), {
                .color = 0xFF38BDF8,
                .font_size = 12.0f,
                .font_weight = FontWeight::Medium,
            }),
        }));
        double ram_frac = mem_info.total_gb > 0 ? (mem_info.used_gb / mem_info.total_gb) : 0.0;
        items.push_back(buildProgressBar(ram_frac, 0xFF38BDF8, 8.0f));

        items.push_back(buildDivider());
        items.push_back(buildSectionHeader("Swap Space"));
        items.push_back(buildInfoRow("Total Swap", formatGigaBytes(mem_info.swap_total_gb)));
        items.push_back(buildInfoRow("Used Swap", formatGigaBytes(mem_info.swap_used_gb)));

        std::ostringstream swap_ss;
        swap_ss << std::fixed << std::setprecision(2) << mem_info.swap_used_gb << " GB / " << mem_info.swap_total_gb << " GB";
        items.push_back(container({
            .align = Alignment::Center,
            .margin = StyleInsets::only(8_px, 0_px, 4_px, 0_px),
            .child = text(swap_ss.str(), {
                .color = 0xFFA855F7,
                .font_size = 12.0f,
                .font_weight = FontWeight::Medium,
            }),
        }));
        double swap_frac = mem_info.swap_total_gb > 0 ? (mem_info.swap_used_gb / mem_info.swap_total_gb) : 0.0;
        items.push_back(buildProgressBar(swap_frac, 0xFFA855F7, 8.0f));

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 3: Motherboard ────────────────
    WidgetPtr buildMoboTab() {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Motherboard / BIOS"));
        items.push_back(buildInfoRow("Vendor", mobo_info.vendor));
        items.push_back(buildInfoRow("Model Name", mobo_info.name));
        items.push_back(buildInfoRow("Version", mobo_info.version));

        items.push_back(buildDivider());
        items.push_back(buildSectionHeader("BIOS"));
        items.push_back(buildInfoRow("BIOS Vendor", mobo_info.bios_vendor));
        items.push_back(buildInfoRow("BIOS Version", mobo_info.bios_version));
        items.push_back(buildInfoRow("BIOS Date", mobo_info.bios_date));

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 4: Sensors ────────────────
    WidgetPtr buildSensorsTab() {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Hardware Sensors"));

        if (sensors.empty()) {
            items.push_back(container({
                .align = Alignment::Center,
                .padding = StyleInsets::symmetric(20_px, 0_px),
                .child = text("No thermal sensors detected on this device", {
                    .color = 0xFF94A3B8,
                    .font_size = 14.0f,
                }),
            }));
        } else {
            for (const auto& s : sensors) {
                Color temp_c = 0xFF38BDF8; // cool cyan
                if (s.temp_celsius > 75.0) temp_c = 0xFFEF4444; // hot red
                else if (s.temp_celsius > 55.0) temp_c = 0xFFF59E0B; // warm amber

                items.push_back(buildInfoRow(s.label, formatCelsius(s.temp_celsius), temp_c));
            }
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 5: Storage ────────────────
    WidgetPtr buildStorageTab() {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Storage Devices"));

        if (mounts.empty()) {
            items.push_back(container({
                .align = Alignment::Center,
                .padding = StyleInsets::symmetric(20_px, 0_px),
                .child = text("No active physical storage mounts detected", {
                    .color = 0xFF94A3B8,
                    .font_size = 14.0f,
                }),
            }));
        } else {
            for (const auto& m : mounts) {
                items.push_back(container({
                    .margin = StyleInsets::only(6_px, 0_px, 12_px, 0_px),
                    .child = column({
                        .children = {
                            buildInfoRow("Mount: " + m.mount_point + " (" + formatGigaBytes(m.total_gb) + " Total)",
                                         formatGigaBytes(m.used_gb) + " Used / " + formatGigaBytes(m.free_gb) + " Free"),
                            container({
                                .margin = StyleInsets::only(6_px, 0_px, 0_px, 0_px),
                                .child = buildProgressBar(m.percentage_used / 100.0, 0xFF3B82F6, 8.0f),
                            }),
                        },
                    }),
                }));
            }
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    WidgetPtr buildContentTab() {
        switch (current_tab) {
            case 0: return buildOsInfoTab();
            case 1: return buildCpuTab();
            case 2: return buildMemTab();
            case 3: return buildMoboTab();
            case 4: return buildSensorsTab();
            case 5: return buildStorageTab();
            default: return buildOsInfoTab();
        }
    }

    WidgetPtr build(BuildContext&) override {
        auto body = container({
            .width = 100_pct,
            .padding = StyleInsets::symmetric(14_px, 20_px),
            .child = column({
                .width = 100_pct,
                .children = {
                    buildTabBar(),
                    container({
                        .width = 100_pct,
                        .height = 490_px,
                        .margin = StyleInsets::only(14_px, 0_px, 0_px, 0_px),
                        .child = scrollView(
                            container({
                                .width = 100_pct,
                                .padding = StyleInsets::symmetric(4_px, 8_px),
                                .child = buildContentTab(),
                            })
                        ),
                    }),
                },
            }),
        });

        return windowFrame(WindowFrameProps{
            .content = body,
            .title = "VAXP Hardware Info",
            .border_radius = 16.0f,
            .border_color = 0x334AC9FF,
            .border_width = 1.5f,
            .background_color = 0x4D000000,
            .titlebar_background_color = 0x00000000,
            .titlebar_inactive_background_color = 0x00000000,
            .titlebar_style = TitleBarStyle::VAXPOS,
            .enable_resize = true,
        });
    }
};

std::unique_ptr<State> VSysInfoApp::createState() {
    return std::make_unique<VSysInfoAppState>();
}
