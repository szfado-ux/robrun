#pragma once

#include <cmath>
#include <cstdint>

namespace robrun::sdk {

    struct Vec2 final {
        float x{ 0.0f };
        float y{ 0.0f };

        [[nodiscard]] constexpr Vec2 operator+(const Vec2& rhs) const noexcept { return { x + rhs.x, y + rhs.y }; }
        [[nodiscard]] constexpr Vec2 operator-(const Vec2& rhs) const noexcept { return { x - rhs.x, y - rhs.y }; }
        [[nodiscard]] constexpr Vec2 operator*(float s) const noexcept { return { x * s, y * s }; }

        [[nodiscard]] float length_sq() const noexcept { return x * x + y * y; }
        [[nodiscard]] float length() const noexcept { return std::sqrt(length_sq()); }
    };

    struct Vec3 final {
        float x{ 0.0f };
        float y{ 0.0f };
        float z{ 0.0f };

        [[nodiscard]] constexpr Vec3 operator+(const Vec3& rhs) const noexcept { return { x + rhs.x, y + rhs.y, z + rhs.z }; }
        [[nodiscard]] constexpr Vec3 operator-(const Vec3& rhs) const noexcept { return { x - rhs.x, y - rhs.y, z - rhs.z }; }
        [[nodiscard]] constexpr Vec3 operator*(float s) const noexcept { return { x * s, y * s, z * s }; }

        [[nodiscard]] static constexpr float dot(const Vec3& a, const Vec3& b) noexcept {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }

        [[nodiscard]] static constexpr Vec3 cross(const Vec3& a, const Vec3& b) noexcept {
            return {
                a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x };
        }

        [[nodiscard]] float length_sq() const noexcept { return dot(*this, *this); }
        [[nodiscard]] float length() const noexcept { return std::sqrt(length_sq()); }

        [[nodiscard]] float distance_to(const Vec3& other) const noexcept {
            return (*this - other).length();
        }
    };

    struct Vec4 final {
        float x{ 0.0f };
        float y{ 0.0f };
        float z{ 0.0f };
        float w{ 0.0f };
    };

    struct Quat final {
        float x{ 0.0f };
        float y{ 0.0f };
        float z{ 0.0f };
        float w{ 1.0f };
    };

    struct Mat4x4 final {
        float m[4][4]{
            { 1.0f, 0.0f, 0.0f, 0.0f },
            { 0.0f, 1.0f, 0.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, 0.0f, 1.0f } };
    };

    struct ColorRgba final {
        float r{ 1.0f };
        float g{ 1.0f };
        float b{ 1.0f };
        float a{ 1.0f };
    };

    struct AABB final {
        Vec3 min{};
        Vec3 max{};

        [[nodiscard]] constexpr Vec3 center() const noexcept {
            return (min + max) * 0.5f;
        }

        [[nodiscard]] constexpr Vec3 extents() const noexcept {
            return (max - min) * 0.5f;
        }
    };

} // namespace robrun::sdkpragma once
