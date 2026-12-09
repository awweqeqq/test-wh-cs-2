#pragma once
#include <cstdint>

// ============================================================================
//  ОФФСЕТЫ CS2  (меняются с патчами игры!)
// ----------------------------------------------------------------------------
//  Как обновить:
//   1. Скачай dump:  https://github.com/a2x/cs2-dumper
//      (или зайди на github -> a2x/cs2-dumper -> Releases / latest dump online)
//   2. Возьми из dump JSON значения:
//        client.dll  ->  dwEntityList, dwLocalPlayerPawn, dwViewMatrix
//        classes     ->  C_BaseEntity.m_iHealth, m_iTeamNum, m_lifeState, m_vOldOrigin
//   3. Подставий их сюда. Пока оффсеты вручную не обновлены — ESP ничего не найдёт.
//
//  Ниже — значения на момент написания (обновляй после апдейтов Valve).
// ============================================================================

namespace off {

    // --- client.dll: базовые адреса (pointer-оффсеты) ---
    constexpr std::uintptr_t dwEntityList       = 0x1A2F6E0;
    constexpr std::uintptr_t dwLocalPlayerPawn   = 0x1A0F4C0;
    constexpr std::uintptr_t dwViewMatrix        = 0x1A5B6A0;

    // --- схема сущности C_BaseEntity / pawn ---
    constexpr std::uintptr_t m_iHealth           = 0x34C;
    constexpr std::uintptr_t m_iTeamNum          = 0x3C4;
    constexpr std::uintptr_t m_lifeState         = 0x350;
    constexpr std::uintptr_t m_vOldOrigin        = 0x1328; // Vector3 (позиция)

    // Высота модели игрока в юнитах (для головы бокса)
    constexpr float kHeadOffset = 72.0f;

    // Максимум игроков в матче (entity index)
    constexpr int kMaxPlayers = 64;
}