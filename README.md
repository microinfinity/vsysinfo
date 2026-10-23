# VAXP Hardware Info (vsysinfo)

VAXP Hardware Info (`vsysinfo`) is a native, hardware-accelerated system monitoring tool developed with the **ENKI UI Framework** in pure C++20. It provides real-time diagnostics and hardware telemetry across the VAXP OS ecosystem through direct `/sys` and `/proc` kernel interfaces.

---

## Features

- **System Diagnostics**: Distribution details, kernel version, desktop compositor, architecture, hardware model, shell, and graphics adapters.
- **Processor Telemetry**: CPU model, core/thread count, L3 cache sizing, and live per-core frequency monitoring.
- **Memory & Swap**: Accurate physical memory and swap statistics with responsive usage progress visualization.
- **Motherboard & BIOS**: Manufacturer, product name, BIOS vendor, version, and release date.
- **Hardware Thermal Sensors**: Real-time component temperature monitoring via the Linux `hwmon` subsystem with dynamic color-coded thermal states.
- **Storage Subsystem**: Mount points, filesystem types, and live capacity usage bars via `statvfs`.
- **Sovereign Interface**: Client-Side Decoration (CSD) with VAXPOS obsidian theme, Skia GPU rendering, and asynchronous background polling.

---

## Requirements

- **C++ Standard**: C++20 compatible compiler (`g++ >= 11` or `clang++ >= 14`)
- **Build System**: `meson` (>= 0.60.0), `ninja`
- **Libraries**:
  - `enki` (VAXP OS Declarative UI Framework)
  - `pciutils` (Hardware PCI device enumeration)
  - `threads` (Standard POSIX threading)

---

## Building from Source

1. **Configure the build directory:**
   ```bash
   meson setup build --prefix=/usr --buildtype=release
   ```

2. **Compile the binary:**
   ```bash
   ninja -C build
   ```

3. **Run the application:**
   ```bash
   ./build/vsysinfo
   ```

---

## Installation

To install `vsysinfo` system-wide into `/usr/bin` along with its desktop metadata and icons:

```bash
sudo ninja -C build install
```

---

## Debian Packaging

To build a standalone Debian package (`.deb`):

```bash
./package.sh
```

This generates `vsysinfo_0.1.0_amd64.deb` ready for deployment.

---

## License

Part of the VAXP OS Sovereign Desktop Ecosystem. All rights reserved.
