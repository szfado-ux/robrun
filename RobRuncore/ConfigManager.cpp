#include "ConfigManager.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace robrun::cfg {

    namespace {

        constexpr uint32_t kExpectedMagic = 0x52424346u;
        constexpr uint32_t kSupportedVersion = 1u;

        float clamp_finite(float value, float min_val, float max_val, float fallback) noexcept {
            if (!std::isfinite(value)) {
                return fallback;
            }
            return std::clamp(value, min_val, max_val);
        }

        sdk::ColorRgba sanitize_color(sdk::ColorRgba c) noexcept {
            c.r = clamp_finite(c.r, 0.0f, 1.0f, 1.0f);
            c.g = clamp_finite(c.g, 0.0f, 1.0f, 1.0f);
            c.b = clamp_finite(c.b, 0.0f, 1.0f, 1.0f);
            c.a = clamp_finite(c.a, 0.0f, 1.0f, 1.0f);
            return c;
        }

        void sanitize_profile(ProfileConfig& p, const char* default_name) noexcept {
            if (p.name.empty() || p.name.size() > 64) {
                p.name = default_name;
            }

            p.aimbot.fov_px = clamp_finite(p.aimbot.fov_px, 1.0f, 1800.0f, 90.0f);
            p.aimbot.smooth = clamp_finite(p.aimbot.smooth, 1.0f, 100.0f, 5.0f);
            p.aimbot.max_distance = clamp_finite(p.aimbot.max_distance, 1.0f, 5000.0f, 250.0f);

            p.player_esp.max_distance = clamp_finite(p.player_esp.max_distance, 1.0f, 5000.0f, 300.0f);
            for (auto& role : p.player_esp.roles) {
                role.color = sanitize_color(role.color);
            }

            p.loot_esp.max_distance = clamp_finite(p.loot_esp.max_distance, 1.0f, 5000.0f, 150.0f);
            p.loot_esp.global_min_value = std::max<int32_t>(0, p.loot_esp.global_min_value);
            for (auto& cat : p.loot_esp.categories) {
                cat.min_value = std::max<int32_t>(0, cat.min_value);
                cat.color = sanitize_color(cat.color);
            }

            p.world_esp.max_distance = clamp_finite(p.world_esp.max_distance, 1.0f, 5000.0f, 200.0f);
            p.world_esp.color = sanitize_color(p.world_esp.color);

            if (static_cast<uint8_t>(p.radar.mode) > static_cast<uint8_t>(RadarMode::Square)) {
                p.radar.mode = RadarMode::Off;
            }
            p.radar.scale = clamp_finite(p.radar.scale, 0.1f, 5.0f, 1.0f);
            p.radar.range = clamp_finite(p.radar.range, 10.0f, 5000.0f, 150.0f);
            p.radar.position.x = clamp_finite(p.radar.position.x, -4096.0f, 4096.0f, 120.0f);
            p.radar.position.y = clamp_finite(p.radar.position.y, -4096.0f, 4096.0f, 120.0f);
            p.radar.size = clamp_finite(p.radar.size, 32.0f, 1024.0f, 180.0f);

            p.bodybag_esp.max_distance = clamp_finite(p.bodybag_esp.max_distance, 1.0f, 5000.0f, 200.0f);
            p.bodybag_esp.color = sanitize_color(p.bodybag_esp.color);

            p.null_chams.color = sanitize_color(p.null_chams.color);

            p.base_esp.max_distance = clamp_finite(p.base_esp.max_distance, 1.0f, 5000.0f, 500.0f);
            p.base_esp.color = sanitize_color(p.base_esp.color);

            p.workbench_esp.max_distance = clamp_finite(p.workbench_esp.max_distance, 1.0f, 5000.0f, 200.0f);
            p.workbench_esp.color = sanitize_color(p.workbench_esp.color);

            p.vehicle_esp.max_distance = clamp_finite(p.vehicle_esp.max_distance, 1.0f, 5000.0f, 400.0f);
            p.vehicle_esp.color = sanitize_color(p.vehicle_esp.color);

            p.offscreen_arrows.radius = clamp_finite(p.offscreen_arrows.radius, 16.0f, 2000.0f, 140.0f);
            p.offscreen_arrows.size = clamp_finite(p.offscreen_arrows.size, 2.0f, 128.0f, 10.0f);
            p.offscreen_arrows.color = sanitize_color(p.offscreen_arrows.color);
        }

        void write_u32(std::ostream& os, uint32_t v) {
            os.write(reinterpret_cast<const char*>(&v), sizeof(v));
        }

        void write_i32(std::ostream& os, int32_t v) {
            os.write(reinterpret_cast<const char*>(&v), sizeof(v));
        }

        void write_f32(std::ostream& os, float v) {
            os.write(reinterpret_cast<const char*>(&v), sizeof(v));
        }

        void write_bool(std::ostream& os, bool v) {
            const uint8_t b = v ? 1u : 0u;
            os.write(reinterpret_cast<const char*>(&b), sizeof(b));
        }

        void write_color(std::ostream& os, const sdk::ColorRgba& c) {
            write_f32(os, c.r);
            write_f32(os, c.g);
            write_f32(os, c.b);
            write_f32(os, c.a);
        }

        void write_str(std::ostream& os, const std::string& s) {
            const uint32_t len = static_cast<uint32_t>(std::min<size_t>(s.size(), 256));
            write_u32(os, len);
            if (len > 0) {
                os.write(s.data(), len);
            }
        }

        bool read_u32(std::istream& is, uint32_t& out) {
            is.read(reinterpret_cast<char*>(&out), sizeof(out));
            return is.good();
        }

        bool read_i32(std::istream& is, int32_t& out) {
            is.read(reinterpret_cast<char*>(&out), sizeof(out));
            return is.good();
        }

        bool read_f32(std::istream& is, float& out) {
            is.read(reinterpret_cast<char*>(&out), sizeof(out));
            return is.good();
        }

        bool read_bool(std::istream& is, bool& out) {
            uint8_t b = 0;
            is.read(reinterpret_cast<char*>(&b), sizeof(b));
            if (!is.good() || b > 1u) {
                return false;
            }
            out = (b != 0u);
            return true;
        }

        bool read_color(std::istream& is, sdk::ColorRgba& out) {
            return read_f32(is, out.r) && read_f32(is, out.g) && read_f32(is, out.b) && read_f32(is, out.a);
        }

        bool read_str(std::istream& is, std::string& out) {
            uint32_t len = 0;
            if (!read_u32(is, len) || len > 256u) {
                return false;
            }
            out.resize(len);
            if (len > 0) {
                is.read(out.data(), len);
            }
            return is.good();
        }

        void serialize_profile(std::ostream& os, const ProfileConfig& p) {
            write_str(os, p.name);

            write_bool(os, p.aimbot.enabled);
            write_f32(os, p.aimbot.fov_px);
            write_f32(os, p.aimbot.smooth);
            write_f32(os, p.aimbot.max_distance);
            write_bool(os, p.aimbot.target_head);
            write_bool(os, p.aimbot.visible_only);
            write_i32(os, p.aimbot.key_vk);

            write_bool(os, p.player_esp.enabled);
            write_f32(os, p.player_esp.max_distance);
            for (const auto& r : p.player_esp.roles) {
                write_bool(os, r.enabled);
                write_bool(os, r.box);
                write_bool(os, r.skeleton);
                write_bool(os, r.health_bar);
                write_bool(os, r.name);
                write_bool(os, r.distance);
                write_color(os, r.color);
            }

            write_bool(os, p.loot_esp.enabled);
            write_f32(os, p.loot_esp.max_distance);
            write_i32(os, p.loot_esp.global_min_value);
            for (const auto& c : p.loot_esp.categories) {
                write_bool(os, c.enabled);
                write_i32(os, c.min_value);
                write_color(os, c.color);
            }

            write_bool(os, p.world_esp.enabled);
            write_f32(os, p.world_esp.max_distance);
            write_color(os, p.world_esp.color);

            write_u32(os, static_cast<uint32_t>(p.radar.mode));
            write_f32(os, p.radar.scale);
            write_f32(os, p.radar.range);
            write_f32(os, p.radar.position.x);
            write_f32(os, p.radar.position.y);
            write_f32(os, p.radar.size);

            write_bool(os, p.bodybag_esp.enabled);
            write_f32(os, p.bodybag_esp.max_distance);
            write_color(os, p.bodybag_esp.color);

            write_bool(os, p.null_chams.enabled);
            write_bool(os, p.null_chams.wireframe);
            write_color(os, p.null_chams.color);

            write_bool(os, p.base_esp.enabled);
            write_f32(os, p.base_esp.max_distance);
            write_color(os, p.base_esp.color);

            write_bool(os, p.workbench_esp.enabled);
            write_f32(os, p.workbench_esp.max_distance);
            for (bool b : p.workbench_esp.types) {
                write_bool(os, b);
            }
            write_color(os, p.workbench_esp.color);

            write_bool(os, p.vehicle_esp.enabled);
            write_f32(os, p.vehicle_esp.max_distance);
            for (bool b : p.vehicle_esp.types) {
                write_bool(os, b);
            }
            write_color(os, p.vehicle_esp.color);

            write_bool(os, p.offscreen_arrows.enabled);
            write_f32(os, p.offscreen_arrows.radius);
            write_f32(os, p.offscreen_arrows.size);
            write_color(os, p.offscreen_arrows.color);
        }

        bool deserialize_profile(std::istream& is, ProfileConfig& p) {
            if (!read_str(is, p.name)) {
                return false;
            }

            if (!read_bool(is, p.aimbot.enabled) ||
                !read_f32(is, p.aimbot.fov_px) ||
                !read_f32(is, p.aimbot.smooth) ||
                !read_f32(is, p.aimbot.max_distance) ||
                !read_bool(is, p.aimbot.target_head) ||
                !read_bool(is, p.aimbot.visible_only) ||
                !read_i32(is, p.aimbot.key_vk)) {
                return false;
            }

            if (!read_bool(is, p.player_esp.enabled) ||
                !read_f32(is, p.player_esp.max_distance)) {
                return false;
            }
            for (auto& r : p.player_esp.roles) {
                if (!read_bool(is, r.enabled) ||
                    !read_bool(is, r.box) ||
                    !read_bool(is, r.skeleton) ||
                    !read_bool(is, r.health_bar) ||
                    !read_bool(is, r.name) ||
                    !read_bool(is, r.distance) ||
                    !read_color(is, r.color)) {
                    return false;
                }
            }

            if (!read_bool(is, p.loot_esp.enabled) ||
                !read_f32(is, p.loot_esp.max_distance) ||
                !read_i32(is, p.loot_esp.global_min_value)) {
                return false;
            }
            for (auto& c : p.loot_esp.categories) {
                if (!read_bool(is, c.enabled) ||
                    !read_i32(is, c.min_value) ||
                    !read_color(is, c.color)) {
                    return false;
                }
            }

            if (!read_bool(is, p.world_esp.enabled) ||
                !read_f32(is, p.world_esp.max_distance) ||
                !read_color(is, p.world_esp.color)) {
                return false;
            }

            uint32_t radar_mode = 0;
            if (!read_u32(is, radar_mode) ||
                !read_f32(is, p.radar.scale) ||
                !read_f32(is, p.radar.range) ||
                !read_f32(is, p.radar.position.x) ||
                !read_f32(is, p.radar.position.y) ||
                !read_f32(is, p.radar.size)) {
                return false;
            }
            p.radar.mode = static_cast<RadarMode>(radar_mode);

            if (!read_bool(is, p.bodybag_esp.enabled) ||
                !read_f32(is, p.bodybag_esp.max_distance) ||
                !read_color(is, p.bodybag_esp.color)) {
                return false;
            }

            if (!read_bool(is, p.null_chams.enabled) ||
                !read_bool(is, p.null_chams.wireframe) ||
                !read_color(is, p.null_chams.color)) {
                return false;
            }

            if (!read_bool(is, p.base_esp.enabled) ||
                !read_f32(is, p.base_esp.max_distance) ||
                !read_color(is, p.base_esp.color)) {
                return false;
            }

            if (!read_bool(is, p.workbench_esp.enabled) ||
                !read_f32(is, p.workbench_esp.max_distance)) {
                return false;
            }
            for (bool& b : p.workbench_esp.types) {
                if (!read_bool(is, b)) {
                    return false;
                }
            }
            if (!read_color(is, p.workbench_esp.color)) {
                return false;
            }

            if (!read_bool(is, p.vehicle_esp.enabled) ||
                !read_f32(is, p.vehicle_esp.max_distance)) {
                return false;
            }
            for (bool& b : p.vehicle_esp.types) {
                if (!read_bool(is, b)) {
                    return false;
                }
            }
            if (!read_color(is, p.vehicle_esp.color)) {
                return false;
            }

            if (!read_bool(is, p.offscreen_arrows.enabled) ||
                !read_f32(is, p.offscreen_arrows.radius) ||
                !read_f32(is, p.offscreen_arrows.size) ||
                !read_color(is, p.offscreen_arrows.color)) {
                return false;
            }

            return true;
        }

        std::string bytes_to_hex(const std::string& raw) {
            static constexpr char kHex[] = "0123456789ABCDEF";
            std::string out;
            out.reserve(raw.size() * 2);
            for (unsigned char c : raw) {
                out.push_back(kHex[(c >> 4) & 0x0F]);
                out.push_back(kHex[c & 0x0F]);
            }
            return out;
        }

        bool hex_nibble(char ch, uint8_t& out) noexcept {
            if (ch >= '0' && ch <= '9') {
                out = static_cast<uint8_t>(ch - '0');
                return true;
            }
            if (ch >= 'A' && ch <= 'F') {
                out = static_cast<uint8_t>(10 + (ch - 'A'));
                return true;
            }
            if (ch >= 'a' && ch <= 'f') {
                out = static_cast<uint8_t>(10 + (ch - 'a'));
                return true;
            }
            return false;
        }

        bool hex_to_bytes(std::string_view hex, std::string& out) {
            // Pomijamy biale znaki z koncow/poczatku schowka
            while (!hex.empty() && (hex.front() == ' ' || hex.front() == '\t' || hex.front() == '\r' || hex.front() == '\n')) {
                hex.remove_prefix(1);
            }
            while (!hex.empty() && (hex.back() == ' ' || hex.back() == '\t' || hex.back() == '\r' || hex.back() == '\n')) {
                hex.remove_suffix(1);
            }
            if (hex.empty() || (hex.size() % 2) != 0 || hex.size() > 65536) {
                return false;
            }

            out.clear();
            out.reserve(hex.size() / 2);
            for (size_t i = 0; i < hex.size(); i += 2) {
                uint8_t hi = 0;
                uint8_t lo = 0;
                if (!hex_nibble(hex[i], hi) || !hex_nibble(hex[i + 1], lo)) {
                    return false;
                }
                out.push_back(static_cast<char>((hi << 4) | lo));
            }
            return true;
        }

    } // namespace

    ConfigManager::ConfigManager() noexcept {
        bundle_.legit.name = "Legit";
        bundle_.rage.name = "Rage";
        bundle_.other.name = "Other";
        sanitize();
    }

    ConfigManager::ConfigManager(ConfigBundle initial) noexcept
        : bundle_(std::move(initial)) {
        sanitize();
    }

    void ConfigManager::set_active_slot(ConfigSlot slot) noexcept {
        if (static_cast<uint8_t>(slot) > static_cast<uint8_t>(ConfigSlot::Other)) {
            bundle_.active_slot = ConfigSlot::Legit;
            return;
        }
        bundle_.active_slot = slot;
    }

    const ProfileConfig& ConfigManager::profile(ConfigSlot slot) const noexcept {
        switch (slot) {
        case ConfigSlot::Rage:
            return bundle_.rage;
        case ConfigSlot::Other:
            return bundle_.other;
        case ConfigSlot::Legit:
        default:
            return bundle_.legit;
        }
    }

    ProfileConfig& ConfigManager::profile(ConfigSlot slot) noexcept {
        return const_cast<ProfileConfig&>(static_cast<const ConfigManager&>(*this).profile(slot));
    }

    const ProfileConfig& ConfigManager::active_profile() const noexcept {
        return profile(bundle_.active_slot);
    }

    ProfileConfig& ConfigManager::active_profile() noexcept {
        return profile(bundle_.active_slot);
    }

    void ConfigManager::sanitize() noexcept {
        bundle_.magic = kExpectedMagic;
        bundle_.version = kSupportedVersion;
        if (static_cast<uint8_t>(bundle_.active_slot) > static_cast<uint8_t>(ConfigSlot::Other)) {
            bundle_.active_slot = ConfigSlot::Legit;
        }
        sanitize_profile(bundle_.legit, "Legit");
        sanitize_profile(bundle_.rage, "Rage");
        sanitize_profile(bundle_.other, "Other");
    }

    ConfigResult ConfigManager::save_to_file(const std::filesystem::path& path) const {
        if (path.empty()) {
            return ConfigResult::fail(ConfigError::InvalidArgument, "Empty config path");
        }

        std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return ConfigResult::fail(ConfigError::IoFailed, "Failed to open config file for writing");
        }

        write_u32(ofs, kExpectedMagic);
        write_u32(ofs, kSupportedVersion);
        write_u32(ofs, static_cast<uint32_t>(bundle_.active_slot));
        serialize_profile(ofs, bundle_.legit);
        serialize_profile(ofs, bundle_.rage);
        serialize_profile(ofs, bundle_.other);

        if (!ofs.good()) {
            return ConfigResult::fail(ConfigError::IoFailed, "Failed while writing config file");
        }
        return ConfigResult::success();
    }

    ConfigResult ConfigManager::load_from_file(const std::filesystem::path& path) {
        if (path.empty()) {
            return ConfigResult::fail(ConfigError::InvalidArgument, "Empty config path");
        }

        std::ifstream ifs(path, std::ios::binary);
        if (!ifs.is_open()) {
            return ConfigResult::fail(ConfigError::IoFailed, "Failed to open config file for reading");
        }

        uint32_t magic = 0;
        uint32_t version = 0;
        uint32_t slot = 0;
        if (!read_u32(ifs, magic) || !read_u32(ifs, version) || !read_u32(ifs, slot)) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Corrupted config header");
        }
        if (magic != kExpectedMagic) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Invalid config magic");
        }
        if (version != kSupportedVersion) {
            return ConfigResult::fail(ConfigError::VersionMismatch, "Unsupported config version");
        }

        ConfigBundle loaded{};
        loaded.active_slot = static_cast<ConfigSlot>(slot);
        if (!deserialize_profile(ifs, loaded.legit) ||
            !deserialize_profile(ifs, loaded.rage) ||
            !deserialize_profile(ifs, loaded.other)) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Corrupted config profile payload");
        }

        bundle_ = std::move(loaded);
        sanitize();
        return ConfigResult::success();
    }

    ConfigResult ConfigManager::export_slot_to_clipboard(ConfigSlot slot) const {
        std::ostringstream oss(std::ios::binary);
        write_u32(oss, kExpectedMagic);
        write_u32(oss, kSupportedVersion);
        serialize_profile(oss, profile(slot));

        const std::string hex = bytes_to_hex(oss.str());
        if (hex.empty()) {
            return ConfigResult::fail(ConfigError::ClipboardFailed, "Empty serialized profile");
        }

        if (!::OpenClipboard(nullptr)) {
            return ConfigResult::fail(ConfigError::ClipboardFailed, "OpenClipboard failed");
        }

        if (!::EmptyClipboard()) {
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::ClipboardFailed, "EmptyClipboard failed");
        }

        const size_t byte_len = hex.size() + 1;
        HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, byte_len);
        if (!hMem) {
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::ClipboardFailed, "GlobalAlloc failed");
        }

        void* ptr = ::GlobalLock(hMem);
        if (!ptr) {
            ::GlobalFree(hMem);
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::ClipboardFailed, "GlobalLock failed");
        }

        std::memcpy(ptr, hex.c_str(), byte_len);
        ::GlobalUnlock(hMem);

        if (!::SetClipboardData(CF_TEXT, hMem)) {
            ::GlobalFree(hMem);
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::ClipboardFailed, "SetClipboardData failed");
        }

        ::CloseClipboard();
        return ConfigResult::success();
    }

    ConfigResult ConfigManager::import_slot_from_clipboard(ConfigSlot slot) {
        if (!::IsClipboardFormatAvailable(CF_TEXT)) {
            return ConfigResult::fail(ConfigError::EmptyClipboard, "CF_TEXT not available in clipboard");
        }

        if (!::OpenClipboard(nullptr)) {
            return ConfigResult::fail(ConfigError::ClipboardFailed, "OpenClipboard failed");
        }

        HANDLE hData = ::GetClipboardData(CF_TEXT);
        if (!hData) {
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::EmptyClipboard, "GetClipboardData returned null");
        }

        const char* pszText = static_cast<const char*>(::GlobalLock(hData));
        if (!pszText) {
            ::CloseClipboard();
            return ConfigResult::fail(ConfigError::ClipboardFailed, "GlobalLock failed");
        }

        const std::string clipboard_str(pszText);
        ::GlobalUnlock(hData);
        ::CloseClipboard();

        std::string raw_bytes;
        if (!hex_to_bytes(clipboard_str, raw_bytes)) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Invalid hex payload in clipboard");
        }

        std::istringstream iss(raw_bytes, std::ios::binary);
        uint32_t magic = 0;
        uint32_t version = 0;
        if (!read_u32(iss, magic) || !read_u32(iss, version)) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Corrupted clipboard header");
        }
        if (magic != kExpectedMagic) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Invalid clipboard magic");
        }
        if (version != kSupportedVersion) {
            return ConfigResult::fail(ConfigError::VersionMismatch, "Unsupported clipboard version");
        }

        ProfileConfig imported{};
        if (!deserialize_profile(iss, imported)) {
            return ConfigResult::fail(ConfigError::ParseFailed, "Corrupted clipboard profile data");
        }

        sanitize_profile(imported, "Imported");
        profile(slot) = std::move(imported);
        return ConfigResult::success();
    }

} // namespace robrun::cfg