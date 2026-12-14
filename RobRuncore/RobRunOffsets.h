#pragma once

#include <cstddef>
#include <cstdint>

namespace robrun::sdk {

    namespace unverified {

        inline constexpr uint64_t kGameAssemblyBaseRva = 0;
        inline constexpr uint64_t kUnityPlayerBaseRva = 0;
        inline constexpr uint64_t kCameraStateOffset = 0;
        inline constexpr uint64_t kBattleModelOffset = 0;
        inline constexpr uint64_t kBattleEntitiesModelOffset = 0;
        inline constexpr uint64_t kWorldEntitiesModelOffset = 0;
        inline constexpr uint64_t kBattleCharacterSlotsModelOffset = 0;
        inline constexpr uint64_t kCarModelOffset = 0;
        inline constexpr uint64_t kHelicopterModelOffset = 0;

    } // namespace unverified

    [[nodiscard]] constexpr bool is_offset_verified(uint64_t offset) noexcept {
        // Zmien na (offset != 0) po wpisaniu prawdziwych RVA/offsetow z dumpa lub analizy.
        (void)offset;
        return false;
    }

} // namespace robrun::sdk