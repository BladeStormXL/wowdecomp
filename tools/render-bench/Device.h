#ifndef TOOLS_RENDERBENCH_DEVICE_H
#define TOOLS_RENDERBENCH_DEVICE_H

/**
 * What a card decides for the client, asked in small drawings with one right answer: how far a depth bias moves a surface, and
 * the pixels counted by more occlusion queries than a frame of the game begins.
 */

enum DEVICE_STATE {
    DEVICE_RUNNING,
    DEVICE_RIGHT,
    DEVICE_WRONG,
};

/**
 * Goes on for one frame, in a paint of the screen layer.
 *
 * @return DEVICE_RUNNING until the last frame
 */
DEVICE_STATE DevicePaint();

#endif
