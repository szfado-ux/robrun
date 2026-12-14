#pragma once

#include "GameModels.h"
#include "Il2CppReader.h"
#include "MemoryReader.h"
#include "RobRunOffsets.h"
#include <cstddef>
#include <cstdint>

namespace robrun::sdk {

    class GameStateReader final {
    public:
        GameStateReader(
            const mem::IMemoryReader& reader,
            const Il2CppReader& il2cpp,
            uint64_t game_assembly_base = 0,
            uint64_t unity_player_base = 0) noexcept;

        void set_module_bases(uint64_t game_assembly_base, uint64_t unity_player_base) noexcept;
        [[nodiscard]] uint64_t game_assembly_base() const noexcept { return game_assembly_base_; }
        [[nodiscard]] uint64_t unity_player_base() const noexcept { return unity_player_base_; }

        [[nodiscard]] bool has_verified_offsets() const noexcept;
        [[nodiscard]] bool has_camera_offsets() const noexcept;
        [[nodiscard]] bool has_battle_offsets() const noexcept;
        [[nodiscard]] bool has_world_vehicle_offsets() const noexcept;
        [[nodiscard]] size_t verified_offset_count() const noexcept;
        [[nodiscard]] constexpr size_t total_offset_count() const noexcept { return 9; }

        [[nodiscard]] mem::Result<GameSnapshot> read_snapshot() const;

    private:
        [[nodiscard]] CameraState read_camera_state() const;
        void read_battle_models(GameSnapshot& out) const;
        void read_world_and_vehicles(GameSnapshot& out) const;

        const mem::IMemoryReader& reader_;
        const Il2CppReader& il2cpp_;
        uint64_t game_assembly_base_{ 0 };
        uint64_t unity_player_base_{ 0 };
    };

} // namespace robrun::sdk