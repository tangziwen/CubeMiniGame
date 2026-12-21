#ifndef TZW_VEC3I_H
#define TZW_VEC3I_H

#include <cstddef>
#include <functional>

namespace tzw {

struct vec3i
{
    int x = 0;
    int y = 0;
    int z = 0;

    constexpr vec3i() = default;
    explicit constexpr vec3i(int value) : x(value), y(value), z(value) {}
    constexpr vec3i(int theX, int theY, int theZ) : x(theX), y(theY), z(theZ) {}

    constexpr bool operator==(const vec3i& other) const
    {
        return x == other.x && y == other.y && z == other.z;
    }

    constexpr bool operator!=(const vec3i& other) const
    {
        return !(*this == other);
    }

    constexpr vec3i operator+(const vec3i& other) const
    {
        return vec3i(x + other.x, y + other.y, z + other.z);
    }

    constexpr vec3i operator-(const vec3i& other) const
    {
        return vec3i(x - other.x, y - other.y, z - other.z);
    }

    constexpr vec3i operator*(int value) const
    {
        return vec3i(x * value, y * value, z * value);
    }

    constexpr vec3i operator/(int value) const
    {
        return vec3i(x / value, y / value, z / value);
    }

    constexpr vec3i operator%(int value) const
    {
        return vec3i(x % value, y % value, z % value);
    }
};

} // namespace tzw

namespace std {

template<>
struct hash<tzw::vec3i>
{
    size_t operator()(const tzw::vec3i& value) const noexcept
    {
        size_t seed = 1469598103934665603ull;
        seed ^= static_cast<size_t>(value.x) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        seed ^= static_cast<size_t>(value.y) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        seed ^= static_cast<size_t>(value.z) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        return seed;
    }
};

} // namespace std

#endif // TZW_VEC3I_H
