/// @file vsysinfo_app.cpp
/// @brief VAXP Hardware Info (vsysinfo) — ENKI Desktop Reactive App Implementation.
#include "vsysinfo_app.hpp"
#include "../core/sysinfo_engine.hpp"
#include "../core/global_menu_exporter.hpp"

#include "enki/app/theme.hpp"
#include "enki/widgets/window_frame.hpp"
#include "enki/widgets/container.hpp"
#include "enki/widgets/flexbox.hpp"
#include "enki/widgets/stack.hpp"
#include "enki/widgets/text.hpp"
#include "enki/widgets/gesture_detector.hpp"
#include "enki/widgets/scroll_view.hpp"
#include "enki/widgets/image.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <numbers>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>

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

WidgetPtr buildDivider(const ThemeData& theme) {
    return container({
        .color = theme.separator,
        .width = 100_pct,
        .height = 1_px,
        .margin = StyleInsets::symmetric(14_px, 0_px),
    });
}

WidgetPtr buildSectionHeader(const std::string& title, const ThemeData& theme) {
    return container({
        .width = 100_pct,
        .margin = StyleInsets::only(0_px, 0_px, 12_px, 0_px),
        .child = text(title, {
            .color = theme.text,
            .font_size = 17.0f,
            .font_weight = FontWeight::Bold,
        }),
    });
}

WidgetPtr buildInfoRow(const std::string& label, const std::string& value,
                       const ThemeData& theme, std::optional<Color> value_color = std::nullopt) {
    return container({
        .width = 100_pct,
        .margin = StyleInsets::symmetric(5_px, 0_px),
        .child = row({
            .justify_content = Justify::SpaceBetween,
            .align_items = Align::Center,
            .width = 100_pct,
            .children = {
                text(label, {
                    .color = theme.disabled_text,
                    .font_size = 13.5f,
                    .font_weight = FontWeight::Medium,
                }),
                text(value, {
                    .color = value_color.value_or(theme.text),
                    .font_size = 13.5f,
                    .font_weight = FontWeight::SemiBold,
                }),
            },
        }),
    });
}

WidgetPtr buildProgressBar(double fraction, const ThemeData& theme, Color fill_color, float height = 8.0f) {
    fraction = std::clamp(fraction, 0.0, 1.0);
    return container({
        .color = theme.muted_plate,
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

// ── Spring-Animated Sovereign Pill Tab Control (matches Calendar) ──

class SovereignSegmentedControl : public StatefulWidget {
public:
    std::vector<std::string> items;
    int selected_index;
    ThemeData theme;
    float item_width;
    float height;
    std::function<void(int)> on_selected;

    SovereignSegmentedControl(std::vector<std::string> labels, int active_idx, ThemeData t,
                              float seg_w, float h, std::function<void(int)> cb)
        : StatefulWidget(Key::string("vsysinfo_tabs")),
          items(std::move(labels)), selected_index(active_idx), theme(std::move(t)),
          item_width(seg_w), height(h), on_selected(std::move(cb)) {}

    [[nodiscard]] std::unique_ptr<State> createState() override;
    [[nodiscard]] std::string_view typeName() const override { return "SovereignSegmentedControl"; }
};

class SovereignSegmentedControlState : public State {
public:
    float plate_pos_ = 0.0f;
    float plate_vel_ = 0.0f;
    float plate_stretch_ = 0.0f;
    int pressed_idx_ = -1;
    bool initialized_ = false;

    size_t frame_cb_ = 0;
    std::chrono::steady_clock::time_point last_tick_{};

    void ensureTickerRunning() {
        if (frame_cb_ != 0) return;
        last_tick_ = std::chrono::steady_clock::now();
        frame_cb_ = SchedulerBinding::instance().addFrameCallback([this]() {
            if (!mounted()) {
                stopTicker();
                return;
            }
            const auto* w = static_cast<const SovereignSegmentedControl*>(widget());
            const auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - last_tick_).count();
            last_tick_ = now;
            dt = std::clamp(dt, 0.001f, 0.05f);

            const float target = static_cast<float>(w->selected_index);
            const float offset = plate_pos_ - target;

            if (std::abs(offset) > 1e-4f || std::abs(plate_vel_) > 1e-3f) {
                constexpr float kGlideResponse = 0.30f;
                constexpr float kStretch       = 0.08f;
                const float omega = 2.0f * std::numbers::pi_v<float> / kGlideResponse;
                const float coeff = plate_vel_ + omega * offset;
                const float decay = std::exp(-omega * dt);
                const float next  = (offset + coeff * dt) * decay;
                plate_vel_ = (coeff - omega * (offset + coeff * dt)) * decay;

                if (std::abs(next) < 1e-3f && std::abs(plate_vel_) < 1e-2f) {
                    setState([this, target]() {
                        plate_pos_ = target;
                        plate_vel_ = 0.0f;
                        plate_stretch_ = 0.0f;
                    });
                    stopTicker();
                } else {
                    const float top_speed = omega / std::numbers::e_v<float>;
                    const float next_pos = target + next;
                    const float next_stretch = kStretch * std::min(1.0f, std::abs(plate_vel_) / top_speed);
                    setState([this, next_pos, next_stretch]() {
                        plate_pos_ = next_pos;
                        plate_stretch_ = next_stretch;
                    });
                }
            } else {
                plate_pos_ = target;
                plate_vel_ = 0.0f;
                plate_stretch_ = 0.0f;
                stopTicker();
            }
        });
    }

    void stopTicker() {
        if (frame_cb_ != 0) {
            SchedulerBinding::instance().removeFrameCallback(frame_cb_);
            frame_cb_ = 0;
        }
    }

    void initState() override {
        State::initState();
        const auto* w = static_cast<const SovereignSegmentedControl*>(widget());
        plate_pos_ = static_cast<float>(w->selected_index);
        initialized_ = true;
    }

    void dispose() override {
        stopTicker();
        State::dispose();
    }

    WidgetPtr build(BuildContext&) override {
        const auto* w = static_cast<const SovereignSegmentedControl*>(widget());
        const auto& t = w->theme;
        const int count = static_cast<int>(w->items.size());
        if (count <= 0) return container();

        if (!initialized_) {
            plate_pos_ = static_cast<float>(w->selected_index);
            initialized_ = true;
        } else if (std::abs(plate_pos_ - static_cast<float>(w->selected_index)) > 1e-4f) {
            ensureTickerRunning();
        }

        constexpr float kTrackPad   = 2.0f;
        constexpr float kPlateInset = 2.0f;
        const float inner_w = w->item_width * static_cast<float>(count);
        const float inner_h = w->height - 2.0f * kTrackPad;
        const float total_w = inner_w + 2.0f * kTrackPad;

        const float grown_w   = w->item_width * (1.0f + plate_stretch_);
        const float raw_x     = kTrackPad + w->item_width * plate_pos_ - (grown_w - w->item_width) * 0.5f;
        const float clamped_x = std::clamp(raw_x, kTrackPad, kTrackPad + inner_w - grown_w);
        const float plate_x   = clamped_x + kPlateInset;
        const float plate_y   = kTrackPad + kPlateInset;
        const float plate_w   = std::max(12.0f, grown_w - 2.0f * kPlateInset);
        const float plate_h   = std::max(12.0f, inner_h - 2.0f * kPlateInset);
        const float plate_r   = plate_h * 0.5f;

        WidgetPtr sliding_plate = Positioned{
            .child  = container(ContainerProps{
                .color = t.control_plate,
                .border_radius = BorderRadius::circular(plate_r),
                .box_shadow = {BoxShadow::standard(t.control_plate_shadow, 2.4f, 1.0f)},
                .width = StyleValue::point(plate_w),
                .height = StyleValue::point(plate_h),
            }),
            .top    = StyleValue::point(plate_y),
            .left   = StyleValue::point(plate_x),
            .width  = StyleValue::point(plate_w),
            .height = StyleValue::point(plate_h),
        };

        std::vector<WidgetPtr> seg_labels;
        for (int i = 0; i < count; ++i) {
            const bool is_pressed = (pressed_idx_ == i);
            const Color lbl_col = is_pressed ? t.control_text_pressed : t.text;
            auto lbl_box = container(ContainerProps{
                .align = Alignment::Center,
                .width = StyleValue::point(w->item_width),
                .height = StyleValue::point(inner_h),
                .child = text(w->items[static_cast<size_t>(i)], TextStyle{
                    .color = lbl_col,
                    .font_size = 12.0f,
                    .font_weight = FontWeight::Medium,
                }),
            });

            auto cb = w->on_selected;
            GestureDetectorProps gp;
            gp.hit_test_behavior = HitTestBehavior::Opaque;
            gp.cursor_type = SystemCursor::Pointer;
            gp.child = lbl_box;
            gp.on_tap_down = [this, i](const TapDownDetails&) {
                if (mounted()) setState([this, i]() { pressed_idx_ = i; });
            };
            gp.on_tap_up = [this](const TapUpDetails&) {
                if (mounted()) setState([this]() { pressed_idx_ = -1; });
            };
            gp.on_tap_cancel = [this]() {
                if (mounted()) setState([this]() { pressed_idx_ = -1; });
            };
            gp.on_tap = [this, cb, i]() {
                if (mounted()) setState([this]() { pressed_idx_ = -1; });
                if (cb) cb(i);
            };
            seg_labels.push_back(std::make_shared<GestureDetector>(gp));
        }

        WidgetPtr labels_layer = Positioned{
            .child  = row(RowProps{
                .align_items = Align::Center,
                .width = StyleValue::point(inner_w),
                .height = StyleValue::point(inner_h),
                .children = std::move(seg_labels),
            }),
            .top    = StyleValue::point(kTrackPad),
            .left   = StyleValue::point(kTrackPad),
            .width  = StyleValue::point(inner_w),
            .height = StyleValue::point(inner_h),
        };

        return container(ContainerProps{
            .color = t.muted_plate,
            .border_radius = BorderRadius::circular(w->height * 0.5f),
            .width = StyleValue::point(total_w),
            .height = StyleValue::point(w->height),
            .child = stack(StackProps{
                .children = { sliding_plate, labels_layer },
                .width = StyleValue::point(total_w),
                .height = StyleValue::point(w->height),
            }),
        });
    }
};

std::unique_ptr<State> SovereignSegmentedControl::createState() {
    return std::make_unique<SovereignSegmentedControlState>();
}

} // namespace

class VSysInfoAppState : public State {
public:
    struct MetricsSnapshot {
        bool full = false;
        CpuInfo cpu_info;
        MemInfo mem_info;
        MoboInfo mobo_info;
        std::vector<GpuDevice> gpus;
        std::vector<SensorReading> sensors;
        std::vector<StorageMount> mounts;
    };

    int current_tab = 0;
    bool secondary_loaded_ = false;
    bool gpus_loaded_ = false;

    OsInfo os_info;
    CpuInfo cpu_info;
    MemInfo mem_info;
    MoboInfo mobo_info;
    std::vector<GpuDevice> gpus;
    std::vector<SensorReading> sensors;
    std::vector<StorageMount> mounts;
    std::string logo_path;

    GlobalMenuExporter global_menu_;
    int win_w_ = 860;
    SlotId resize_slot_ = 0;
    size_t poll_cb_ = 0;

    std::atomic<bool> timer_running{false};
    std::atomic<bool> refresh_requested_{false};
    std::mutex snap_mu_;
    std::optional<MetricsSnapshot> pending_snap_;
    std::thread update_thread;

    GlobalMenuState buildMenuState() const {
        int tmode = 0;
        switch (ThemeManager::mode()) {
            case ThemeMode::System: tmode = 0; break;
            case ThemeMode::Light:  tmode = 1; break;
            case ThemeMode::Dark:   tmode = 2; break;
            case ThemeMode::Live:   tmode = 3; break;
        }
        return GlobalMenuState{
            .current_tab = current_tab,
            .theme_mode  = tmode,
        };
    }

    void refreshMetricsNow() {
        refresh_requested_.store(true, std::memory_order_release);
    }

    void handleMenuAction(GlobalMenuAction act) {
        using A = GlobalMenuAction;
        switch (act) {
            case A::Refresh:        refreshMetricsNow(); break;
            case A::QuitApp:        if (App::instance()) App::instance()->quit(); break;
            case A::TabSystemInfo:  if (current_tab != 0) setState([this]() { current_tab = 0; }); break;
            case A::TabProcessor:   if (current_tab != 1) setState([this]() { current_tab = 1; }); break;
            case A::TabMemory:      if (current_tab != 2) setState([this]() { current_tab = 2; }); break;
            case A::TabMotherboard: if (current_tab != 3) setState([this]() { current_tab = 3; }); break;
            case A::TabSensors:     if (current_tab != 4) setState([this]() { current_tab = 4; }); break;
            case A::TabStorage:     if (current_tab != 5) setState([this]() { current_tab = 5; }); break;
            case A::ThemeSystem:    ThemeManager::setMode(ThemeMode::System); break;
            case A::ThemeLight:     ThemeManager::setMode(ThemeMode::Light); break;
            case A::ThemeDark:      ThemeManager::setMode(ThemeMode::Dark); break;
            case A::ThemeLive:      ThemeManager::setMode(ThemeMode::Live); break;
            case A::None:           break;
        }
        global_menu_.sync_state(buildMenuState());
    }

    void initState() override {
        State::initState();

        // Tab 0 (System Info) loads immediately (< 1ms) — zero blocking shell commands
        logo_path = SysInfoEngine::findLogoPath();
        os_info   = SysInfoEngine::getOsInfo();

        if (App::instance()) {
            auto& win = App::instance()->window();
            Size sz = win.getSize();
            if (sz.width > 0.0f) win_w_ = static_cast<int>(sz.width);
            resize_slot_ = win.onResize().connect([this](int w, int) {
                if (!mounted()) return;
                if (w > 0 && w != win_w_) {
                    setState([this, w]() { win_w_ = w; });
                }
            });
        }

        global_menu_.start(buildMenuState());
        poll_cb_ = SchedulerBinding::instance().addFrameCallback([this]() {
            if (!mounted()) return;

            for (auto act : global_menu_.take_pending_actions()) {
                handleMenuAction(act);
            }

            std::optional<MetricsSnapshot> snap;
            {
                std::lock_guard<std::mutex> lk(snap_mu_);
                if (pending_snap_.has_value()) {
                    snap = std::move(pending_snap_);
                    pending_snap_.reset();
                }
            }
            if (snap.has_value()) {
                setState([this, s = std::move(*snap)]() mutable {
                    if (s.full) {
                        cpu_info          = std::move(s.cpu_info);
                        mem_info          = std::move(s.mem_info);
                        mobo_info         = std::move(s.mobo_info);
                        gpus              = std::move(s.gpus);
                        sensors           = std::move(s.sensors);
                        mounts            = std::move(s.mounts);
                        os_info.gpu_names.clear();
                        for (const auto& g : gpus) os_info.gpu_names.push_back(g.name);
                        gpus_loaded_      = true;
                        secondary_loaded_ = true;
                    } else {
                        cpu_info.current_freq_mhz = std::move(s.cpu_info.current_freq_mhz);
                        mem_info = std::move(s.mem_info);
                        sensors  = std::move(s.sensors);
                        mounts   = std::move(s.mounts);
                    }
                });
            }
        });

        // Load secondary tabs (CPU, RAM, Board, Sensors, Storage, GPUs) off the UI thread
        timer_running = true;
        update_thread = std::thread([this]() {
            int logical_cores = 0;
            {
                MetricsSnapshot init_snap;
                init_snap.full      = true;
                init_snap.cpu_info  = SysInfoEngine::getCpuInfo();
                init_snap.mem_info  = SysInfoEngine::getMemInfo();
                init_snap.mobo_info = SysInfoEngine::getMoboInfo();
                init_snap.sensors   = SysInfoEngine::getSensorReadings();
                init_snap.mounts    = SysInfoEngine::getStorageMounts();
                init_snap.gpus      = SysInfoEngine::getGpuInfo();
                logical_cores       = init_snap.cpu_info.logical_cores;

                if (!timer_running) return;
                std::lock_guard<std::mutex> lk(snap_mu_);
                pending_snap_ = std::move(init_snap);
            }

            while (timer_running) {
                for (int step = 0; step < 24 && timer_running; ++step) {
                    if (refresh_requested_.exchange(false, std::memory_order_acq_rel)) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                if (!timer_running) break;

                MetricsSnapshot dyn_snap;
                dyn_snap.full     = false;
                dyn_snap.cpu_info = SysInfoEngine::getCpuInfo(true, logical_cores);
                dyn_snap.mem_info = SysInfoEngine::getMemInfo();
                dyn_snap.sensors  = SysInfoEngine::getSensorReadings();
                dyn_snap.mounts   = SysInfoEngine::getStorageMounts();

                std::lock_guard<std::mutex> lk(snap_mu_);
                if (!pending_snap_.has_value() || !pending_snap_->full) {
                    pending_snap_ = std::move(dyn_snap);
                }
            }
        });
    }

    void dispose() override {
        if (poll_cb_ != 0) {
            SchedulerBinding::instance().removeFrameCallback(poll_cb_);
            poll_cb_ = 0;
        }
        global_menu_.stop();
        if (App::instance() && resize_slot_ != 0) {
            App::instance()->window().onResize().disconnect(resize_slot_);
            resize_slot_ = 0;
        }
        timer_running = false;
        if (update_thread.joinable()) {
            update_thread.join();
        }
        State::dispose();
    }

    // ──────────────── Tab 0: System Info ────────────────
    WidgetPtr buildOsInfoTab(const ThemeData& theme) {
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

        items.push_back(buildInfoRow("Distribution", os_info.os_name, theme));
        items.push_back(buildInfoRow("Desktop Environment", os_info.desktop_env, theme));
        items.push_back(buildInfoRow("Composer", os_info.window_manager, theme));
        items.push_back(buildInfoRow("Kernel Version", os_info.kernel_version, theme));
        items.push_back(buildInfoRow("OS Type", os_info.os_type, theme));
        items.push_back(buildInfoRow("Computer Model", os_info.computer_model, theme));
        items.push_back(buildInfoRow("Shell", os_info.shell_type, theme));

        items.push_back(buildDivider(theme));

        items.push_back(buildInfoRow("Total RAM", formatGigaBytes(os_info.total_ram_gb), theme));
        items.push_back(buildInfoRow("Total Disk Space", formatGigaBytes(os_info.total_disk_gb), theme));

        if (!os_info.gpu_names.empty()) {
            for (size_t i = 0; i < os_info.gpu_names.size(); ++i) {
                std::string label = (i == 0) ? "Graphics Adapters" : "";
                items.push_back(buildInfoRow(label, os_info.gpu_names[i], theme));
            }
        } else {
            items.push_back(buildInfoRow("Graphics Adapters",
                                         gpus_loaded_ ? "Integrated Display" : "Detecting...",
                                         theme));
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 1: Processor ────────────────
    WidgetPtr buildCpuTab(const ThemeData& theme) {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Processor (CPU)", theme));
        items.push_back(buildInfoRow("Model Name", cpu_info.model_name, theme));
        items.push_back(buildInfoRow("Vendor", cpu_info.vendor_id, theme));
        items.push_back(buildInfoRow("Cores", std::to_string(cpu_info.physical_cores) + " Cores / " + std::to_string(cpu_info.logical_cores) + " Threads", theme));
        items.push_back(buildInfoRow("L3 Cache", std::to_string(cpu_info.cache_size_kb) + " KB", theme));

        items.push_back(buildDivider(theme));
        items.push_back(buildSectionHeader("Live Frequencies", theme));

        size_t n = cpu_info.current_freq_mhz.size();
        for (size_t i = 0; i < n; i += 2) {
            std::string c1_label = "Core " + std::to_string(i);
            std::string c1_val = formatMegaHz(cpu_info.current_freq_mhz[i]);

            WidgetPtr col1 = container({
                .flex = 1.0f,
                .child = buildInfoRow(c1_label, c1_val, theme, theme.accent),
            });

            WidgetPtr col2;
            if (i + 1 < n) {
                std::string c2_label = "Core " + std::to_string(i + 1);
                std::string c2_val = formatMegaHz(cpu_info.current_freq_mhz[i + 1]);
                col2 = container({
                    .margin = StyleInsets::only(0_px, 0_px, 0_px, 20_px),
                    .flex = 1.0f,
                    .child = buildInfoRow(c2_label, c2_val, theme, theme.accent),
                });
            } else {
                col2 = container({ .flex = 1.0f });
            }

            items.push_back(container({
                .width = 100_pct,
                .margin = StyleInsets::symmetric(3_px, 0_px),
                .child = row({
                    .width = 100_pct,
                    .children = { col1, col2 },
                }),
            }));
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 2: Memory ────────────────
    WidgetPtr buildMemTab(const ThemeData& theme) {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Memory (RAM)", theme));
        items.push_back(buildInfoRow("Total RAM", formatGigaBytes(mem_info.total_gb), theme));
        items.push_back(buildInfoRow("Used RAM", formatGigaBytes(mem_info.used_gb) + " (" + formatGigaBytes(mem_info.available_gb) + " available)", theme));

        std::ostringstream pct_ss;
        pct_ss << std::fixed << std::setprecision(1) << mem_info.used_percent << "% Used";
        items.push_back(container({
            .align = Alignment::Center,
            .margin = StyleInsets::only(8_px, 0_px, 4_px, 0_px),
            .child = text(pct_ss.str(), {
                .color = theme.accent,
                .font_size = 12.0f,
                .font_weight = FontWeight::Medium,
            }),
        }));
        double ram_frac = mem_info.total_gb > 0 ? (mem_info.used_gb / mem_info.total_gb) : 0.0;
        items.push_back(buildProgressBar(ram_frac, theme, theme.accent, 8.0f));

        items.push_back(buildDivider(theme));
        items.push_back(buildSectionHeader("Swap Space", theme));
        items.push_back(buildInfoRow("Total Swap", formatGigaBytes(mem_info.swap_total_gb), theme));
        items.push_back(buildInfoRow("Used Swap", formatGigaBytes(mem_info.swap_used_gb), theme));

        constexpr Color kSwapAccent = 0xFFA855F7;
        std::ostringstream swap_ss;
        swap_ss << std::fixed << std::setprecision(2) << mem_info.swap_used_gb << " GB / " << mem_info.swap_total_gb << " GB";
        items.push_back(container({
            .align = Alignment::Center,
            .margin = StyleInsets::only(8_px, 0_px, 4_px, 0_px),
            .child = text(swap_ss.str(), {
                .color = kSwapAccent,
                .font_size = 12.0f,
                .font_weight = FontWeight::Medium,
            }),
        }));
        double swap_frac = mem_info.swap_total_gb > 0 ? (mem_info.swap_used_gb / mem_info.swap_total_gb) : 0.0;
        items.push_back(buildProgressBar(swap_frac, theme, kSwapAccent, 8.0f));

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 3: Motherboard ────────────────
    WidgetPtr buildMoboTab(const ThemeData& theme) {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Motherboard / BIOS", theme));
        items.push_back(buildInfoRow("Vendor", mobo_info.vendor, theme));
        items.push_back(buildInfoRow("Model Name", mobo_info.name, theme));
        items.push_back(buildInfoRow("Version", mobo_info.version, theme));

        items.push_back(buildDivider(theme));
        items.push_back(buildSectionHeader("BIOS", theme));
        items.push_back(buildInfoRow("BIOS Vendor", mobo_info.bios_vendor, theme));
        items.push_back(buildInfoRow("BIOS Version", mobo_info.bios_version, theme));
        items.push_back(buildInfoRow("BIOS Date", mobo_info.bios_date, theme));

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 4: Sensors ────────────────
    WidgetPtr buildSensorsTab(const ThemeData& theme) {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Hardware Sensors", theme));

        if (sensors.empty()) {
            items.push_back(container({
                .align = Alignment::Center,
                .padding = StyleInsets::symmetric(20_px, 0_px),
                .child = text("No thermal sensors detected on this device", {
                    .color = theme.disabled_text,
                    .font_size = 14.0f,
                }),
            }));
        } else {
            for (const auto& s : sensors) {
                Color temp_c = theme.accent;
                if (s.temp_celsius > 75.0) temp_c = 0xFFEF4444;
                else if (s.temp_celsius > 55.0) temp_c = 0xFFF59E0B;

                items.push_back(buildInfoRow(s.label, formatCelsius(s.temp_celsius), theme, temp_c));
            }
        }

        return column({
            .width = 100_pct,
            .children = std::move(items),
        });
    }

    // ──────────────── Tab 5: Storage ────────────────
    WidgetPtr buildStorageTab(const ThemeData& theme) {
        std::vector<WidgetPtr> items;
        items.push_back(buildSectionHeader("Storage Devices", theme));

        if (mounts.empty()) {
            items.push_back(container({
                .align = Alignment::Center,
                .padding = StyleInsets::symmetric(20_px, 0_px),
                .child = text("No active physical storage mounts detected", {
                    .color = theme.disabled_text,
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
                                         formatGigaBytes(m.used_gb) + " Used / " + formatGigaBytes(m.free_gb) + " Free", theme),
                            container({
                                .margin = StyleInsets::only(6_px, 0_px, 0_px, 0_px),
                                .child = buildProgressBar(m.percentage_used / 100.0, theme, theme.accent, 8.0f),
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

    WidgetPtr buildContentTab(const ThemeData& theme) {
        if (current_tab == 0) return buildOsInfoTab(theme);
        if (!secondary_loaded_) {
            return container({
                .align = Alignment::Center,
                .width = 100_pct,
                .padding = StyleInsets::symmetric(64_px, 0_px),
                .child = text("Loading...", {
                    .color = theme.disabled_text,
                    .font_size = 13.5f,
                    .font_weight = FontWeight::Medium,
                }),
            });
        }
        switch (current_tab) {
            case 0: return buildOsInfoTab(theme);
            case 1: return buildCpuTab(theme);
            case 2: return buildMemTab(theme);
            case 3: return buildMoboTab(theme);
            case 4: return buildSensorsTab(theme);
            case 5: return buildStorageTab(theme);
            default: return buildOsInfoTab(theme);
        }
    }

    WidgetPtr build(BuildContext&) override {
        return themeBuilder([this](BuildContext&, const ThemeData& theme) -> WidgetPtr {
            global_menu_.sync_state(buildMenuState());

            float cur_w = static_cast<float>(win_w_);
            if (App::instance()) {
                Size live = App::instance()->window().getSize();
                if (live.width > 0.0f) cur_w = live.width;
            }

            // Center the segmented tab bar cleanly across the free CSD header width
            // (16px left spacer + ~116px right window buttons in Sovereign CSD).
            const float avail_w = std::max(540.0f, cur_w - 132.0f);
            const float seg_w   = std::clamp((avail_w - 24.0f) / 6.0f, 82.0f, 96.0f);

            auto tab_switcher = std::make_shared<SovereignSegmentedControl>(
                std::vector<std::string>{
                    "System Info", "Processor", "Memory", "Motherboard", "Sensors", "Storage"
                },
                current_tab,
                theme,
                seg_w,
                32.0f,
                [this](int idx) {
                    if (mounted() && idx != current_tab) {
                        setState([this, idx]() { current_tab = idx; });
                    }
                });

            auto make_drag_zone = []() -> WidgetPtr {
                GestureDetectorProps gp;
                gp.hit_test_behavior = HitTestBehavior::Opaque;
                gp.child = container(ContainerProps{
                    .height = StyleValue::percent(100.0f),
                });
                gp.on_tap_down = [](const TapDownDetails& d) {
                    if (App::instance()) {
                        App::instance()->window().beginMove(d.global_position.x, d.global_position.y, 1);
                    }
                };
                gp.on_double_tap = []() {
                    if (App::instance()) {
                        auto& w = App::instance()->window();
                        w.setMaximized(!w.isMaximized());
                    }
                };
                return expanded(std::make_shared<GestureDetector>(gp));
            };

            auto centered_tabs = row(RowProps{
                .align_items = Align::Center,
                .width = StyleValue::point(avail_w),
                .height = StyleValue::percent(100.0f),
                .children = {
                    make_drag_zone(),
                    tab_switcher,
                    make_drag_zone(),
                },
            });

            auto body = container({
                .width = 100_pct,
                .height = 100_pct,
                .padding = StyleInsets::only(8_px, 22_px, 18_px, 22_px),
                .child = scrollView(
                    container({
                        .width = 100_pct,
                        .padding = StyleInsets::symmetric(4_px, 8_px),
                        .child = buildContentTab(theme),
                    })
                ),
            });

            return windowFrame(WindowFrameProps{
                .content = body,
                .titlebar_title_widget = centered_tabs,
                .title = "VAXP Hardware Info",
                .border_radius = theme.window_radius,
                .border_color = theme.separator,
                .border_width = 1.0f,
                .background_color = theme.background,
                .titlebar_style = TitleBarStyle::Sovereign,
                .enable_resize = true,
            });
        });
    }
};

std::unique_ptr<State> VSysInfoApp::createState() {
    return std::make_unique<VSysInfoAppState>();
}
