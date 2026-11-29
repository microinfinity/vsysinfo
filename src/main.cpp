/// @file main.cpp
/// @brief VAXP Hardware Info (vsysinfo) Main Entrypoint.
/// Pure C++20 sovereign application for VAXP OS.

#include "enki/app/app.hpp"
#include "ui/vsysinfo_app.hpp"
#include <iostream>

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    std::cout << "================================================\n";
    std::cout << "  vsysinfo — VAXP Hardware Info (ENKI C++20)\n";
    std::cout << "================================================\n";

    enki::AppConfig config;
    config.title       = "VAXP Hardware Info";
    config.width       = 860;
    config.height      = 600;
    config.resizable   = true;
    config.enable_csd  = true;
    config.enable_blur = true;
    config.app_id      = "org.vaxp.vsysinfo";
    config.clear_color = enki::Colors::Transparent;

    return enki::runApp(std::make_shared<VSysInfoApp>(), config);
}
