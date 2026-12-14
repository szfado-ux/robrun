#pragma once

#include "MathTypes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace robrun::sdk {

    enum class PlayerRole : uint8_t {
        Role0 = 0,
        Role1,
        Role2,
        Role3,
        Role4,
        Role5,
        Role6,
        Unknown = 255
    };

    enum class LootCategory : uint8_t {
        Category0 = 0,
        Category1,
        Category2,
        Category3,
        Category4,
        Category5,
        Category6,
        Unknown = 255
    };

    enum class LootRarity : uint8_t {
        Common = 0,
        Uncommon,
        Rare,
        Epic,
        Legendary,
        Unknown = 255
    };

    enum class WorkbenchKind : uint8_t {
        Kind0 = 0,
        Kind1,
        Kind2,
        Kind3,
        Kind4,
        Kind5,
        Unknown = 255
    };

    enum class VehicleKind : uint8_t {
        Car = 0,
        Helicopter,
        VehicleKind2,
        VehicleKind3,
        Unknown = 255
    };

    struct CameraState final {
        Vec3 position{};
        Quat rotation{};
        Mat4x4 view_matrix{};
        Mat4x4 projection_matrix{};
        float fov_degrees{ 0.0f };
        bool valid{ false };
    };

    struct PlayerEntity final {
        uint64_t address{ 0 };
        std::string name{};
        PlayerRole role{ PlayerRole::Unknown };
        Vec3 position{};
        Vec3 head_position{};
        Vec3 velocity{};
        float health{ 0.0f };
        float max_health{ 0.0f };
        bool is_local{ false };
        bool is_alive{ false };
        bool valid{ false };
    };

    struct LootEntity final {
        uint64_t address{ 0 };
        std::string name{};
        LootCategory category{ LootCategory::Unknown };
        LootRarity rarity{ LootRarity::Unknown };
        Vec3 position{};
        int32_t value{ 0 };
        int32_t stack_count{ 1 };
        bool valid{ false };
    };

    struct WorldObjectEntity final {
        uint64_t address{ 0 };
        std::string name{};
        Vec3 position{};
        AABB bounds{};
        bool valid{ false };
    };

    struct BodybagEntity final {
        uint64_t address{ 0 };
        std::string owner_name{};
        Vec3 position{};
        bool valid{ false };
    };

    struct BaseEntity final {
        uint64_t address{ 0 };
        std::string label{};
        Vec3 position{};
        AABB bounds{};
        bool valid{ false };
    };

    struct WorkbenchEntity final {
        uint64_t address{ 0 };
        WorkbenchKind kind{ WorkbenchKind::Unknown };
        Vec3 position{};
        bool valid{ false };
    };

    struct VehicleEntity final {
        uint64_t address{ 0 };
        VehicleKind kind{ VehicleKind::Unknown };
        std::string label{};
        Vec3 position{};
        Vec3 velocity{};
        float speed{ 0.0f };
        bool valid{ false };
    };

    struct GameSnapshot final {
        CameraState camera{};
        PlayerEntity local_player{};
        std::vector<PlayerEntity> players{};
        std::vector<LootEntity> loot{};
        std::vector<WorldObjectEntity> world_objects{};
        std::vector<BodybagEntity> bodybags{};
        std::vector<BaseEntity> bases{};
        std::vector<WorkbenchEntity> workbenches{};
        std::vector<VehicleEntity> vehicles{};
        bool data_verified{ false };
    };

} // namespace robrun::sdk#pragma once
