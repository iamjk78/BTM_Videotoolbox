#pragma once

// Tepelný stav systému podle operačního systému — na macOS veřejné
// ProcessInfo.thermalState (macOS nedává číselnou teplotu procesoru bez
// soukromých API). Ukazuje, kdy systém začíná procesor škrtit kvůli
// přehřátí. Jinde (Windows/Linux) je Unknown a pruh stav nezobrazuje.
enum class ThermalState {
    Unknown,
    Nominal,   // normální
    Fair,      // mírně zvýšený
    Serious,   // vysoký — systém škrtí výkon
    Critical,  // kritický
};

ThermalState currentThermalState();
