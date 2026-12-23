#include "engine/base/Coordinate.h"
#include "engine/event/CMouseEvent.h"

CMouseEvent::CMouseEvent() {
    this->x = 0.5f;
    this->y = 0.5f;
}

CMouseEvent& CMouseEvent::operator=(const EVENT_DATA_MOUSE& data) {
    this->mode = data.mode;
    this->button = data.button;
    this->buttonState = data.buttonState;
    this->metaKeyState = data.metaKeyState;
    this->flags = data.flags;
    this->time = data.time;
    this->wheelDistance = data.wheelDistance;
    NDCToDDC(data.x, data.y, &this->x, &this->y);

    return *this;
}
