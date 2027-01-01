#ifndef SOTE_TEXTURE_SCROLL_H
#define SOTE_TEXTURE_SCROLL_H

struct Surface;                 /* render_nodes.h */
struct Mesh;                    /* object.h */

/* x and y are parts of the size of the texture. */
void textureScrollSurface(struct Surface *surface, float x, float y);
void textureScroll(struct Mesh *mesh, void *source, float x, float y);

#endif
