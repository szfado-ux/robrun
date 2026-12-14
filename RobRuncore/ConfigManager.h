#pragma once

#include "ConfigSchema.h"
#include <cstdint>
#include <filesystem>
#include <string>

namespace robrun::cfg {

    enum class ConfigError : uint32_t {
        None = 0,
        InvalidArgument,
        IoFailed,
        ParseFailed,
        VersionMismatch,
        ClipboardFailed,
        EmptyClipboard
    };

    struct ConfigResult final {
        ConfigError error{ ConfigError::None };
        std::string message{};

        [[nodiscard]] constexpr bool ok() const noexcept {
            return error == ConfigError::None;
        }

        [[nodiscard]] constexpr explicit operator bool() const noexcept {
            return ok();
        }

        [[nodiscard]] static ConfigResult success() noexcept {
            return ConfigResult{ ConfigError::None,{} };
        }

        [[nodiscard]] static ConfigResult fail(ConfigError err, std::string msg = {}) noexcept {
            return ConfigResult{ err == ConfigError::None ? ConfigError::IoFailed : err, std::move(msg) };
        }
    };

    class ConfigManager final {
    public:
        ConfigManager() noexcept;
        explicit ConfigManager(ConfigBundle initial) noexcept;

        [[nodiscard]] const ConfigBundle& bundle() const noexcept { return bundle_; }
        [[nodiscard]] ConfigBundle& bundle() noexcept { return bundle_; }

        void set_active_slot(ConfigSlot slot) noexcept;
        [[nodiscard]] ConfigSlot active_slot() const noexcept { return bundle_.active_slot; }

        [[nodiscard]] const ProfileConfig& active_profile() const noexcept;
        [[nodiscard]] ProfileConfig& active_profile() noexcept;

        [[nodiscard]] const ProfileConfig& profile(ConfigSlot slot) const noexcept;
        [[nodiscard]] ProfileConfig& profile(ConfigSlot slot) noexcept;

        void sanitize() noexcept;

        [[nodiscard]] ConfigResult save_to_file(const std::filesystem::path& path) const;
        [[nodiscard]] ConfigResult load_from_file(const std::filesystem::path& path);

        [[nodiscard]] ConfigResult export_slot_to_clipboard(ConfigSlot slot) const;
        [[nodiscard]] ConfigResult import_slot_from_clipboard(ConfigSlot slot);

    private:
        ConfigBundle bundle_{};
    };

} // namespace robrun::cfg