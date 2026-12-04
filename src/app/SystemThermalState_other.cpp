#include "SystemThermalState.hpp"

// Windows/Linux — bez veřejného API pro tepelný stav; pruh ho nezobrazuje.
ThermalState currentThermalState() {
    return ThermalState::Unknown;
}
