#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// Shared by fkSettings and wkExtendedOptions. No padding or tags in this block.
// the 73 native secret-weapon property bytes start at extended.dat offset 0x20
// (after Fort Mode at 0x1F), followed by Mine Strike (49) at 0x69 and
// Worm Strike (50) at 0x72. Reinforcements is the optional final byte at 0x7B.
namespace SecretWeaponSettings
{
    enum Property { Damage, Delay, Retreat, Remembered, CrateAmmo, CrateWeight,
        BlastPower, ExplosionBias, Bomblets, BombDamage, ClusterCount, ClusterDamage, ClusterPower, ClusterAngle, OverrideFuse, HomingDelay, HomingTime, LandSinkRate, Bounces, Stock, Reinforcements, None };
    constexpr size_t NativeSecretWeaponCount = 8;
    constexpr size_t CustomWeaponCount = 2;
    constexpr size_t WeaponCount = NativeSecretWeaponCount + CustomWeaponCount;
    constexpr size_t NativeSecretByteCount = 73;
    constexpr size_t CustomWeaponByteCount = 19;
    constexpr size_t ByteCount = NativeSecretByteCount + CustomWeaponByteCount;
    constexpr size_t FileOffset = 32;
    constexpr size_t FileSize = FileOffset + ByteCount;
    constexpr size_t LegacyFileSize = 0x7B;
    constexpr bool IsCheckbox(Property property) { return property == Remembered || property == Reinforcements; }
    constexpr bool IsCustomWeapon(int id) { return id >= 49; }
    using Bytes = std::array<uint8_t, ByteCount>;
    struct Weapon
    {
        int id;
        size_t offset;
        size_t count;
        Property properties[13];
    };
    // Properties are stored and displayed in this same top-to-bottom order.
    // Custom weapons (IDs 49+) carry Stock as their first byte in extended.dat too.
    constexpr Weapon Weapons[WeaponCount] = {
        {35, 0,13, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, ClusterCount, ClusterPower, ClusterAngle, ClusterDamage, OverrideFuse}},
        {36,13, 8, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage}},
        {39,21, 9, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage, Bounces}},
        {40,30, 9, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage, Bounces}},
        {43,39, 9, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, OverrideFuse}},
        {44,48, 8, {Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage}},
        {47,56, 6, {Delay, Retreat, Remembered, CrateAmmo, CrateWeight, LandSinkRate}},
        {48,62, 9, {Delay, Retreat, CrateAmmo, CrateWeight, Damage, BlastPower, ExplosionBias, HomingDelay, HomingTime}},
        {49,73, 9, {Stock, Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage}},
        {50,82,10, {Stock, Delay, Retreat, CrateAmmo, CrateWeight, BlastPower, ExplosionBias, Bomblets, BombDamage, Reinforcements}}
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
    static_assert(Contiguous() && FileSize == LegacyFileSize + 1, "Append Reinforcements after Worm Strike damage");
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
        return property == Bounces ? 15 : property == OverrideFuse ? 30 : Width(property) == 2 ? 10000 :
            IsCheckbox(property) ? 1 : property == Retreat ? 60 :
            property == Stock || property == Delay || property == CrateAmmo ? 99 :
            property == ExplosionBias || property == CrateWeight ? 100 : 255;
    }
    inline int Default(int id, Property property)
    {
        switch (property)
        {
        case Damage: return id == 48 ? 100 : 75;
        case BombDamage: return id == 39 || id == 49 ? 50 : id == 40 || id == 50 ? 30 : 100;
        case Retreat: return id == 47 ? -1 : 0;
        case CrateAmmo: return id == 43 ? 5 : 1;
        case BlastPower: return 100;
        case ExplosionBias: return id == 44 ? 100 : 0;
        case Bomblets: return id == 39 || id == 40 || id == 49 || id == 50 ? 5 : 1;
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
