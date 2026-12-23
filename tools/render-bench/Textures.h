#ifndef TOOLS_RENDERBENCH_TEXTURES_H
#define TOOLS_RENDERBENCH_TEXTURES_H

/**
 * Texture files the game's archives have none of, or that no archive should have: larger than all the client reads at a time,
 * decoded into more than its buffer, cut short, of a size without sense. They are written in the run folder and asked for as
 * the game asks for its own, while small ones never stop coming. Each is then drawn, and its colours are looked at.
 */

enum TEXTURES_STATE {
    TEXTURES_RUNNING,
    TEXTURES_RIGHT,
    TEXTURES_WRONG,
};

/**
 * Goes on for one frame, in a paint of the screen layer. When it ends well, large files are still being read: the client then
 * has to close with them.
 *
 * @return TEXTURES_RUNNING until the last frame
 */
TEXTURES_STATE TexturesPaint();

/**
 * Reads the header and the levels of every texture of the archives, and prints how many there are of each format and the names
 * of those the client refuses. It needs no device.
 *
 * @return false when one is refused
 */
bool TexturesCheck();

#endif
