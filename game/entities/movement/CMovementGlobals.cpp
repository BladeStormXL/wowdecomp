#include "game/entities/movement/MovementGlobals.h"
#include "game/entities/movement/Movement.h"

CMovementGlobals::~CMovementGlobals() {
    if (this->movementLog) {
        fclose(this->movementLog);
    }

    this->movementLog = nullptr;

    if (this->fallingLog) {
        fclose(this->fallingLog);
    }

    this->fallingLog = nullptr;
}
