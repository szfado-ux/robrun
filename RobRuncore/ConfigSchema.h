#pragma once

#include "MathTypes.h"
#include <array>
#include <cstdint>
#include <string>

namespace robrun::cfg {

    enum class ConfigSlot : uint8_t {
        Legit = 0,
        Rage = 1,
        Other = 2
    };

    enum class RadarMode : uint8_t {
        Off = 0,
        Circular = 1,
        Square = 2
    };

    enum class VehicleFilterType : uint8_t {
        Car = 0,
        Helicopter = 1,
        Type2 = 2,
        Type3 = 3,
        Count = 4
    };

    struct AimbotConfig final {
        bool enabled{ false };
        float fov_px{ 90.0f };
        float smooth{ 5.0f };
        float max_distance{ 250.0f };
        bool target_head{ true };
        bool visible_only{ true };
        int32_t key_vk{ 0 };
    };

    struct RoleEspConfig final {
        bool enabled{ false };
        bool box{ true };
        bool skeleton{ false };
        bool health_bar{ true };
        bool name{ true };
        bool distance{ true };
        sdk::ColorRgba color{ 1.0f, 1.0f, 1.0f, 1.0f };
    };

    struct PlayerEspConfig final {
        bool enabled{ false };
        float max_distance{ 300.0f };
        // 7 rol odpowiadajacych PlayerRole::Role0..Role6
        std::array<RoleEspConfig, 7> roles{};
    };

    struct LootCategoryConfig final {
        bool enabled{ false };
        int32_t min_value{ 0 };
        sdk::ColorRgba color{ 1.0f, 0.9f, 0.2f, 1.0f };
    };

    struct LootEspConfig final {
        bool enabled{ false };
        float max_distance{ 150.0f };
        int32_t global_min_value{ 0 };
        // 7 kategorii odpowiadajacych LootCategory::Category0..Category6
        std::array<LootCategoryConfig, 7> categories{};
    };

    struct WorldEspConfig final {
        bool enabled{ false };
        float max_distance{ 200.0f };
        sdk::ColorRgba color{ 0.4f, 0.8f, 1.0f, 1.0f };
    };

    struct RadarConfig final {
        RadarMode mode{ RadarMode::Off };
        float scale{ 1.0f };
        float range{ 150.0f };
        sdk::Vec2 position{ 120.0f, 120.0f };
        float size{ 180.0f };
    };

    struct BodybagEspConfig final {
        bool enabled{ false };
        float max_distance{ 200.0f };
        sdk::ColorRgba color{ 0.9f, 0.5f, 0.1f, 1.0f };
    };

    struct NullChamsConfig final {
        bool enabled{ false };
        bool wireframe{ false };
        sdk::ColorRgba color{ 0.8f, 0.2f, 0.9f, 0.65f };
    };

    struct BaseEspConfig final {
        bool enabled{ false };
        float max_distance{ 500.0f };
        sdk::ColorRgba color{ 0.2f, 0.9f, 0.4f, 1.0f };
    };

    struct WorkbenchEspConfig final {
        bool enabled{ false };
        float max_distance{ 200.0f };
        // 6 typow odpowiadajacych WorkbenchKind::Kind0..Kind5
        std::array<bool, 6> types{ true, true, true, true, true, true };
        sdk::ColorRgba color{ 0.95f, 0.75f, 0.2f, 1.0f };
    };

    struct VehicleEspConfig final {
        bool enabled{ false };
        float max_distance{ 400.0f };
        // 4 typy pojazdow (Car, Helicopter, Type2, Type3)
        std::array<bool, 4> types{ true, true, true, true };
        sdk::ColorRgba color{ 0.2f, 0.7f, 1.0f, 1.0f };
    };

    struct OffscreenArrowsConfig final {
        bool enabled{ false };
        float radius{ 140.0f };
        float size{ 10.0f };
        sdk::ColorRgba color{ 1.0f, 0.3f, 0.3f, 0.9f };
    };

    struct ProfileConfig final {
        std::string name{ "Default" };
        AimbotConfig aimbot{};
        PlayerEspConfig player_esp{};
        LootEspConfig loot_esp{};
        WorldEspConfig world_esp{};
        RadarConfig radar{};
        BodybagEspConfig bodybag_esp{};
        NullChamsConfig null_chams{};
        BaseEspConfig base_esp{};
        WorkbenchEspConfig workbench_esp{};
        VehicleEspConfig vehicle_esp{};
        OffscreenArrowsConfig offscreen_arrows{};
    };

    struct ConfigBundle final {
        uint32_t magic{ 0x52424346u }; // "RBCF"
        uint32_t version{ 1u };
        ConfigSlot active_slot{ ConfigSlot::Legit };
        ProfileConfig legit{};
        ProfileConfig rage{};
        ProfileConfig other{};
    };

} // namespace robrun::cfg#pragma once
