// offsets.h - все оффсеты AssaultCube 1.3.0.2 (32-bit) в одном месте.
// Если игра обновится, меняем только этот файл.
#pragma once

#include <cstdint>

// ---------- оффсеты модуля ac_client.exe ----------
// Адрес = база ac_client.exe + оффсет
namespace mod {
    constexpr uintptr_t pPlayerBase = 0x0017E0A8;  // указатель на твоего игрока
    constexpr uintptr_t pEntityList = 0x0018AC04;  // указатель на массив указателей на ботов
    constexpr uintptr_t viewFOV     = 0x0018A7CC;  // float
    constexpr uintptr_t playerCount = 0x0018AC0C;  // int
    constexpr uintptr_t matrix      = 0x0017DFD0;  // 16 float
}

// ---------- оффсеты внутри Entity ----------
// Адрес поля = адрес игрока (или бота) + оффсет
namespace ent {
    constexpr uintptr_t headPos     = 0x004;  // 3 float
    constexpr uintptr_t feetPos     = 0x028;  // 3 float
    constexpr uintptr_t viewHeading = 0x034;  // float, 0 - 360
    constexpr uintptr_t viewPitch   = 0x038;  // float, -90 - 90
    constexpr uintptr_t health      = 0x0EC;
    constexpr uintptr_t armor       = 0x0F0;
    constexpr uintptr_t ammoPistol  = 0x12C;
    constexpr uintptr_t ammoAssault = 0x140;
    constexpr uintptr_t grenades    = 0x144;
    constexpr uintptr_t kills       = 0x1DC;
    constexpr uintptr_t deaths      = 0x1E4;
    constexpr uintptr_t fire        = 0x204;  // bool
    constexpr uintptr_t name        = 0x205;  // char[16]
    constexpr uintptr_t team        = 0x30C;
    constexpr uintptr_t dead        = 0x318;
}