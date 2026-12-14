#include "GameStateReader.h"
#include <cmath>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace robrun::sdk {

    namespace {

        // Jawnie niezweryfikowane offsety wewnetrzne struktur/obiektow (do podmiany po analizie builda).
        // Utrzymujemy je w osobnej przestrzeni, aby nie mylic ich z 9 glownymi offsetami z RobRunOffsets.h.
        namespace layout_unverified {
            inline constexpr uint32_t kCameraPositionOffset = 0;
            inline constexpr uint32_t kCameraRotationOffset = 0;
            inline constexpr uint32_t kCameraViewMatrixOffset = 0;
            inline constexpr uint32_t kCameraProjMatrixOffset = 0;
            inline constexpr uint32_t kCameraFovOffset = 0;

            inline constexpr uint32_t kPlayerNamePtrOffset = 0;
            inline constexpr uint32_t kPlayerRoleOffset = 0;
            inline constexpr uint32_t kPlayerPositionOffset = 0;
            inline constexpr uint32_t kPlayerHeadPosOffset = 0;
            inline constexpr uint32_t kPlayerVelocityOffset = 0;
            inline constexpr uint32_t kPlayerHealthOffset = 0;
            inline constexpr uint32_t kPlayerMaxHealthOffset = 0;
            inline constexpr uint32_t kPlayerIsLocalOffset = 0;
            inline constexpr uint32_t kPlayerIsAliveOffset = 0;

            inline constexpr uint32_t kVehicleLabelPtrOffset = 0;
            inline constexpr uint32_t kVehiclePositionOffset = 0;
            inline constexpr uint32_t kVehicleVelocityOffset = 0;
            inline constexpr uint32_t kVehicleSpeedOffset = 0;
        } // namespace layout_unverified

        [[nodiscard]] bool all_true(std::initializer_list<bool> flags) noexcept {
            for (const bool ok : flags) {
                if (!ok) {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] size_t count_true(std::initializer_list<bool> flags) noexcept {
            size_t count = 0;
            for (const bool ok : flags) {
                if (ok) {
                    ++count;
                }
            }
            return count;
        }

        [[nodiscard]] bool is_finite_float(float v) noexcept {
            return std::isfinite(v);
        }

        [[nodiscard]] bool is_reasonable_coord(float v) noexcept {
            return std::isfinite(v) && v > -100000.0f && v < 100000.0f;
        }

        [[nodiscard]] bool is_reasonable_vec3(const Vec3& p) noexcept {
            return is_reasonable_coord(p.x) && is_reasonable_coord(p.y) && is_reasonable_coord(p.z);
        }

        [[nodiscard]] uint64_t resolve_module_address(
            uint64_t module_base,
            uint64_t rva) noexcept {
            if (!Il2CppReader::is_plausible_user_ptr(module_base)) {
                return 0;
            }
            const uint64_t resolved = module_base + rva;
            return Il2CppReader::is_plausible_user_ptr(resolved) ? resolved : 0;
        }

        template <typename EnumT>
        [[nodiscard]] EnumT sanitize_role_or_enum(uint8_t raw, EnumT unknown_val, uint8_t max_known) noexcept {
            return (raw <= max_known) ? static_cast<EnumT>(raw) : unknown_val;
        }

    } // namespace

    GameStateReader::GameStateReader(
        const mem::IMemoryReader& reader,
        const Il2CppReader& il2cpp,
        uint64_t game_assembly_base,
        uint64_t unity_player_base) noexcept
        : reader_(reader)
        , il2cpp_(il2cpp)
        , game_assembly_base_(game_assembly_base)
        , unity_player_base_(unity_player_base) {}

    void GameStateReader::set_module_bases(
        uint64_t game_assembly_base,
        uint64_t unity_player_base) noexcept {
        game_assembly_base_ = game_assembly_base;
        unity_player_base_ = unity_player_base;
    }

    bool GameStateReader::has_verified_offsets() const noexcept {
        return all_true({
            is_offset_verified(unverified::kGameAssemblyBaseRva),
            is_offset_verified(unverified::kUnityPlayerBaseRva),
            is_offset_verified(unverified::kCameraStateOffset),
            is_offset_verified(unverified::kBattleModelOffset),
            is_offset_verified(unverified::kBattleEntitiesModelOffset),
            is_offset_verified(unverified::kWorldEntitiesModelOffset),
            is_offset_verified(unverified::kBattleCharacterSlotsModelOffset),
            is_offset_verified(unverified::kCarModelOffset),
            is_offset_verified(unverified::kHelicopterModelOffset),
            });
    }

    bool GameStateReader::has_camera_offsets() const noexcept {
        return is_offset_verified(unverified::kCameraStateOffset);
    }

    bool GameStateReader::has_battle_offsets() const noexcept {
        return all_true({
            is_offset_verified(unverified::kBattleModelOffset),
            is_offset_verified(unverified::kBattleEntitiesModelOffset),
            is_offset_verified(unverified::kBattleCharacterSlotsModelOffset),
            });
    }

    bool GameStateReader::has_world_vehicle_offsets() const noexcept {
        return all_true({
            is_offset_verified(unverified::kWorldEntitiesModelOffset),
            is_offset_verified(unverified::kCarModelOffset),
            is_offset_verified(unverified::kHelicopterModelOffset),
            });
    }

    size_t GameStateReader::verified_offset_count() const noexcept {
        return count_true({
            is_offset_verified(unverified::kGameAssemblyBaseRva),
            is_offset_verified(unverified::kUnityPlayerBaseRva),
            is_offset_verified(unverified::kCameraStateOffset),
            is_offset_verified(unverified::kBattleModelOffset),
            is_offset_verified(unverified::kBattleEntitiesModelOffset),
            is_offset_verified(unverified::kWorldEntitiesModelOffset),
            is_offset_verified(unverified::kBattleCharacterSlotsModelOffset),
            is_offset_verified(unverified::kCarModelOffset),
            is_offset_verified(unverified::kHelicopterModelOffset),
            });
    }

    mem::Result<GameSnapshot> GameStateReader::read_snapshot() const {
        if (game_assembly_base_ == 0 && unity_player_base_ == 0) {
            return mem::Result<GameSnapshot>::fail(mem::ReadError::NullAddress);
        }

        GameSnapshot snapshot{};
        snapshot.data_verified = has_verified_offsets();
        if (!snapshot.data_verified) {
            return mem::Result<GameSnapshot>::success(snapshot);
        }

        if (has_camera_offsets()) {
            snapshot.camera = read_camera_state();
        }
        if (has_battle_offsets()) {
            read_battle_models(snapshot);
        }
        if (has_world_vehicle_offsets()) {
            read_world_and_vehicles(snapshot);
        }

        return mem::Result<GameSnapshot>::success(snapshot);
    }

    CameraState GameStateReader::read_camera_state() const {
        CameraState cam{};
        if (!has_camera_offsets()) {
            return cam;
        }

        const uint64_t base = (unity_player_base_ != 0) ? unity_player_base_ : game_assembly_base_;
        const uint64_t cam_slot = resolve_module_address(base, unverified::kCameraStateOffset);
        if (cam_slot == 0) {
            return cam;
        }

        const auto cam_ptr = il2cpp_.read_ptr(cam_slot);
        if (!cam_ptr.ok() || !Il2CppReader::is_plausible_user_ptr(cam_ptr.value)) {
            return cam;
        }

        const uint64_t inst = cam_ptr.value;

        if constexpr (layout_unverified::kCameraPositionOffset != 0) {
            if (auto r = il2cpp_.read_field<Vec3>(inst, layout_unverified::kCameraPositionOffset); r.ok() && is_reasonable_vec3(r.value)) {
                cam.position = r.value;
            }
        }
        if constexpr (layout_unverified::kCameraRotationOffset != 0) {
            if (auto r = il2cpp_.read_field<Quat>(inst, layout_unverified::kCameraRotationOffset); r.ok()) {
                cam.rotation = r.value;
            }
        }
        if constexpr (layout_unverified::kCameraViewMatrixOffset != 0) {
            if (auto r = il2cpp_.read_field<Mat4x4>(inst, layout_unverified::kCameraViewMatrixOffset); r.ok()) {
                cam.view_matrix = r.value;
            }
        }
        if constexpr (layout_unverified::kCameraProjMatrixOffset != 0) {
            if (auto r = il2cpp_.read_field<Mat4x4>(inst, layout_unverified::kCameraProjMatrixOffset); r.ok()) {
                cam.projection_matrix = r.value;
            }
        }
        if constexpr (layout_unverified::kCameraFovOffset != 0) {
            if (auto r = il2cpp_.read_field<float>(inst, layout_unverified::kCameraFovOffset); r.ok() && is_finite_float(r.value) && r.value > 1.0f && r.value < 179.0f) {
                cam.fov_degrees = r.value;
            }
        }

        cam.valid = is_reasonable_vec3(cam.position);
        return cam;
    }

    void GameStateReader::read_battle_models(GameSnapshot& out) const {
        if (!has_battle_offsets()) {
            return;
        }

        const uint64_t ga_root = resolve_module_address(
            game_assembly_base_, unverified::kGameAssemblyBaseRva);
        if (ga_root == 0) {
            return;
        }

        const auto battle_model = il2cpp_.read_ptr(ga_root + unverified::kBattleModelOffset);
        const auto battle_entities = il2cpp_.read_ptr(ga_root + unverified::kBattleEntitiesModelOffset);
        const auto char_slots = il2cpp_.read_ptr(ga_root + unverified::kBattleCharacterSlotsModelOffset);

        if (!battle_model.ok() || !Il2CppReader::is_plausible_user_ptr(battle_model.value)) {
            return;
        }
        if (!battle_entities.ok() || !Il2CppReader::is_plausible_user_ptr(battle_entities.value)) {
            return;
        }
        if (!char_slots.ok() || !Il2CppReader::is_plausible_user_ptr(char_slots.value)) {
            return;
        }

        // Przykladowa funkcja parsowania pojedynczego PlayerEntity z adresu instancji.
        // Uruchomi sie pelniej dopiero po ustawieniu offsetow pol w layout_unverified.
        auto parse_player = [&](uint64_t player_addr) -> PlayerEntity {
            PlayerEntity p{};
            if (!Il2CppReader::is_plausible_user_ptr(player_addr)) {
                return p;
            }
            p.address = player_addr;

            if constexpr (layout_unverified::kPlayerNamePtrOffset != 0) {
                if (auto name_ptr = il2cpp_.read_field<uint64_t>(player_addr, layout_unverified::kPlayerNamePtrOffset); name_ptr.ok()) {
                    if (auto s = il2cpp_.read_il2cpp_string_utf8(name_ptr.value); s.ok()) {
                        p.name = std::move(s.value);
                    }
                }
            }
            if constexpr (layout_unverified::kPlayerRoleOffset != 0) {
                if (auto role_raw = il2cpp_.read_field<uint8_t>(player_addr, layout_unverified::kPlayerRoleOffset); role_raw.ok()) {
                    p.role = sanitize_role_or_enum(role_raw.value, PlayerRole::Unknown, static_cast<uint8_t>(PlayerRole::Role6));
                }
            }
            if constexpr (layout_unverified::kPlayerPositionOffset != 0) {
                if (auto pos = il2cpp_.read_field<Vec3>(player_addr, layout_unverified::kPlayerPositionOffset); pos.ok() && is_reasonable_vec3(pos.value)) {
                    p.position = pos.value;
                }
            }
            if constexpr (layout_unverified::kPlayerHeadPosOffset != 0) {
                if (auto head = il2cpp_.read_field<Vec3>(player_addr, layout_unverified::kPlayerHeadPosOffset); head.ok() && is_reasonable_vec3(head.value)) {
                    p.head_position = head.value;
                }
            }
            if constexpr (layout_unverified::kPlayerVelocityOffset != 0) {
                if (auto vel = il2cpp_.read_field<Vec3>(player_addr, layout_unverified::kPlayerVelocityOffset); vel.ok() && is_finite_float(vel.value.x) && is_finite_float(vel.value.y) && is_finite_float(vel.value.z)) {
                    p.velocity = vel.value;
                }
            }
            if constexpr (layout_unverified::kPlayerHealthOffset != 0) {
                if (auto hp = il2cpp_.read_field<float>(player_addr, layout_unverified::kPlayerHealthOffset); hp.ok() && is_finite_float(hp.value)) {
                    p.health = hp.value;
                }
            }
            if constexpr (layout_unverified::kPlayerMaxHealthOffset != 0) {
                if (auto mhp = il2cpp_.read_field<float>(player_addr, layout_unverified::kPlayerMaxHealthOffset); mhp.ok() && is_finite_float(mhp.value)) {
                    p.max_health = mhp.value;
                }
            }
            if constexpr (layout_unverified::kPlayerIsLocalOffset != 0) {
                if (auto loc = il2cpp_.read_field<uint8_t>(player_addr, layout_unverified::kPlayerIsLocalOffset); loc.ok()) {
                    p.is_local = (loc.value != 0);
                }
            }
            if constexpr (layout_unverified::kPlayerIsAliveOffset != 0) {
                if (auto alive = il2cpp_.read_field<uint8_t>(player_addr, layout_unverified::kPlayerIsAliveOffset); alive.ok()) {
                    p.is_alive = (alive.value != 0);
                }
            }

            p.valid = is_reasonable_vec3(p.position) && (p.max_health <= 0.0f || p.health <= p.max_health + 1.0f);
            return p;
            };

        (void)parse_player;
        (void)out;
    }

    void GameStateReader::read_world_and_vehicles(GameSnapshot& out) const {
        if (!has_world_vehicle_offsets()) {
            return;
        }

        const uint64_t ga_root = resolve_module_address(
            game_assembly_base_, unverified::kGameAssemblyBaseRva);
        if (ga_root == 0) {
            return;
        }

        const auto world_entities = il2cpp_.read_ptr(ga_root + unverified::kWorldEntitiesModelOffset);
        const auto car_model = il2cpp_.read_ptr(ga_root + unverified::kCarModelOffset);
        const auto heli_model = il2cpp_.read_ptr(ga_root + unverified::kHelicopterModelOffset);

        auto parse_vehicle = [&](uint64_t addr, VehicleKind kind) -> VehicleEntity {
            VehicleEntity v{};
            if (!Il2CppReader::is_plausible_user_ptr(addr)) {
                return v;
            }
            v.address = addr;
            v.kind = kind;

            if constexpr (layout_unverified::kVehicleLabelPtrOffset != 0) {
                if (auto lbl_ptr = il2cpp_.read_field<uint64_t>(addr, layout_unverified::kVehicleLabelPtrOffset); lbl_ptr.ok()) {
                    if (auto s = il2cpp_.read_il2cpp_string_utf8(lbl_ptr.value); s.ok()) {
                        v.label = std::move(s.value);
                    }
                }
            }
            if constexpr (layout_unverified::kVehiclePositionOffset != 0) {
                if (auto pos = il2cpp_.read_field<Vec3>(addr, layout_unverified::kVehiclePositionOffset); pos.ok() && is_reasonable_vec3(pos.value)) {
                    v.position = pos.value;
                }
            }
            if constexpr (layout_unverified::kVehicleVelocityOffset != 0) {
                if (auto vel = il2cpp_.read_field<Vec3>(addr, layout_unverified::kVehicleVelocityOffset); vel.ok() && is_finite_float(vel.value.x) && is_finite_float(vel.value.y) && is_finite_float(vel.value.z)) {
                    v.velocity = vel.value;
                }
            }
            if constexpr (layout_unverified::kVehicleSpeedOffset != 0) {
                if (auto spd = il2cpp_.read_field<float>(addr, layout_unverified::kVehicleSpeedOffset); spd.ok() && is_finite_float(spd.value) && spd.value >= 0.0f) {
                    v.speed = spd.value;
                }
            }

            v.valid = is_reasonable_vec3(v.position);
            return v;
            };

        if (car_model.ok() && Il2CppReader::is_plausible_user_ptr(car_model.value)) {
            VehicleEntity car = parse_vehicle(car_model.value, VehicleKind::Car);
            if (car.valid) {
                out.vehicles.push_back(std::move(car));
            }
        }

        if (heli_model.ok() && Il2CppReader::is_plausible_user_ptr(heli_model.value)) {
            VehicleEntity heli = parse_vehicle(heli_model.value, VehicleKind::Helicopter);
            if (heli.valid) {
                out.vehicles.push_back(std::move(heli));
            }
        }

        if (world_entities.ok() && Il2CppReader::is_plausible_user_ptr(world_entities.value)) {
            // Tu podepniesz listy/tablice dla LootEntity, WorldObjectEntity, BodybagEntity, BaseEntity i WorkbenchEntity.
        }
    }

} // namespace robrun::sdk