#include "render_nodes.h"
#include "texture_scroll.h"

/*
 * Moves the texture over a surface.
 *
 * guess: file name.
 */

/* Moves the texture of a surface by parts of its size. It starts again after its own width or height. */
void textureScrollSurface(Surface *surface, float x, float y)
{
    Texture *texture;

    if (surface != 0) {
        surface->flags |= SURFACE_SCROLLS;
        texture = surface->texture;
        if (texture != 0) {
            surface->s += x * texture->width;
            if (surface->s > texture->width) {
                surface->s -= texture->width;
            }
            if (surface->s < 0) {
                surface->s += texture->width;
            }
            surface->t += y * texture->height;
            if (surface->t > texture->height) {
                surface->t -= texture->height;
            }
            if (surface->t < 0) {
                surface->t += texture->height;
            }
        }
    }
}

/* The same for a mesh. source: a mover hands over a pointer, the speeder none, and nobody reads it. */
void textureScroll(Mesh *mesh, void *source, float x, float y)
{
    textureScrollSurface(mesh->surface, x, y);
}
