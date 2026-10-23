#pragma once
/// @file vsysinfo_app.hpp
/// @brief VAXP Hardware Info (vsysinfo) — ENKI Desktop Reactive App.
#include "enki/enki.hpp"
#include <memory>

class VSysInfoApp : public enki::StatefulWidget {
public:
    VSysInfoApp() = default;

    std::unique_ptr<enki::State> createState() override;
    [[nodiscard]] std::string_view typeName() const override { return "VSysInfoApp"; }
};
