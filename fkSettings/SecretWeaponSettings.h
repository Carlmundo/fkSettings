#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Wire contract shared with fkSettings. No padding, tags or stock bytes in
// this block: its 73 bytes start at extended.dat offset 0x20, after Fort Mode at 0x1F.
namespace SecretWeaponSettings
{
    enum Property { Damage, Delay, Retreat, Remembered, CrateAmmo, CrateWeight,
        BlastPower, ExplosionBias, Bomblets, BombDamage, ClusterCount, ClusterDamage, ClusterPower, ClusterAngle, OverrideFuse, HomingDelay, HomingTime, LandSinkRate, Bounces, None };
    constexpr size_t WeaponCount = 8;
    constexpr size_t ByteCount = 73;
    constexpr size_t FileOffset = 32;
    constexpr size_t FileSize = FileOffset + ByteCount;
    using Bytes = std::array<uint8_t, ByteCount>;
    struct Weapon
    {
        int id;
        size_t offset;
        size_t count;
        Property properties[13];
    };
    // Properties are stored and displayed in this same top-to-bottom order.
    constexpr Weapon Weapons[WeaponCount] = {
        {35, 0,13, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, ClusterCount, ClusterPower, ClusterAngle, ClusterDamage, OverrideFuse}},
        {36,13, 8, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage}},
        {39,21, 9, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage, Bounces}},
        {40,30, 9, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage, Bounces}},
        {43,39, 9, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, OverrideFuse}},
        {44,48, 8, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage}},
        {47,56, 6, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, LandSinkRate}},
        {48,62, 9, {Delay, Retreat, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, HomingDelay, HomingTime}}
    };
    constexpr size_t Width(Property property)
    {
        return property == HomingDelay || property == HomingTime ? 2 : 1;
    }
    inline size_t FieldOffset(const Weapon& weapon, size_t field)
    {
        size_t offset = weapon.offset;
        for (size_t i = 0; i < field; ++i) offset += Width(weapon.properties[i]);
        return offset;
    }
    constexpr bool Contiguous()
    {
        size_t offset = 0;
        for (const auto& weapon : Weapons)
        {
            if (weapon.offset != offset) return false;
            for (size_t i = 0; i < weapon.count; ++i) offset += Width(weapon.properties[i]);
        }
        return offset == ByteCount;
    }
    static_assert(Contiguous(), "Weapon groups must occupy exactly seventy-three consecutive bytes");
    inline int Decode(Property property, uint8_t value)
    {
        return property == Retreat
            ? (value < 128 ? value : int(value) - 256) : value;
    }
    inline int Read(const Bytes& bytes, size_t offset, Property property)
    {
        return Width(property) == 2 ? bytes[offset] | (int(bytes[offset + 1]) << 8) : Decode(property, bytes[offset]);
    }
    inline void Write(Bytes& bytes, size_t offset, Property property, int value)
    {
        bytes[offset] = static_cast<uint8_t>(value);
        if (Width(property) == 2) bytes[offset + 1] = static_cast<uint8_t>(value >> 8);
    }
    inline int Minimum(Property property)
    {
        return property == Retreat ? -1 : 0;
    }
    inline int Maximum(Property property)
    {
        return property == OverrideFuse ? 30 : Width(property) == 2 ? 10000 :
            property == Remembered ? 1 : property == Retreat ? 60 :
            property == Delay || property == CrateAmmo ? 99 :
            property == ExplosionBias || property == CrateWeight ? 100 : 255;
    }
    inline int Default(int id, Property property)
    {
        switch (property)
        {
        case Damage: return id == 48 ? 100 : 75;
        case BombDamage: return id == 39 ? 50 : id == 40 ? 30 : 100;
        case Retreat: return id == 47 ? -1 : 0;
        case CrateAmmo: return id == 43 ? 5 : 1;
        case BlastPower: return 100;
        case ExplosionBias: return id == 44 ? 100 : 0;
        case Bomblets: return id == 39 || id == 40 ? 5 : 1;
        case ClusterCount: return 5;
        case ClusterDamage: return 60;
        case ClusterPower: return 35;
        case ClusterAngle: return 60;
        case OverrideFuse: return id == 35 ? 10 : 20;
        case HomingDelay: return 100;
        case HomingTime: return 9900;
        case LandSinkRate: return 64;
        case Bounces: return id == 39 ? 2 : 5;
        default: return 0;
        }
    }
    inline Bytes Defaults()
    {
        Bytes bytes{};
        for (const auto& weapon : Weapons)
            for (size_t i = 0; i < weapon.count; ++i)
                Write(bytes, FieldOffset(weapon, i), weapon.properties[i], Default(weapon.id, weapon.properties[i]));
        return bytes;
    }
    inline bool Valid(const Bytes& bytes)
    {
        for (const auto& weapon : Weapons)
            for (size_t i = 0; i < weapon.count; ++i)
            {
                const auto property = weapon.properties[i];
                const int value = Read(bytes, FieldOffset(weapon, i), property);
                if (value < Minimum(property) || value > Maximum(property)) return false;
            }
        return true;
    }
    inline int Get(const Bytes& bytes, size_t weapon, Property property)
    {
        const auto& definition = Weapons[weapon];
        for (size_t i = 0; i < definition.count; ++i)
            if (definition.properties[i] == property)
                return Read(bytes, FieldOffset(definition, i), property);
        return Default(definition.id, property);
    }
    inline void Set(Bytes& bytes, size_t weapon, Property property, int value)
    {
        const auto& definition = Weapons[weapon];
        for (size_t i = 0; i < definition.count; ++i)
            if (definition.properties[i] == property)
            {
                Write(bytes, FieldOffset(definition, i), property, value);
                return;
            }
    }
    inline int Index(int id)
    {
        for (size_t i = 0; i < WeaponCount; ++i)
            if (Weapons[i].id == id) return static_cast<int>(i);
        return -1;
    }
}
