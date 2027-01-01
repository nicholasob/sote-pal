#include "area.h"

/*
 * The areas of a level. Each is linked to those next to it and holds a list of items, see ITEM_* in area.h.
 *
 * guess: defined with the functions on areas. This object has the only text between the neighboring .data sections
 * that is about areas. None of the functions reads the head.
 */

Area *gAreas = 0;

/* Sets what follows an area. Without an area the list begins with the other one. */
Area *areaSetNext(Area *area, Area *next)
{
    if (area == 0) {
        return next;
    }
    area->next = next;
    return area;
}

/* Adds a child: an area that is reached from this one. */
void areaAddChild(Area *area, Area *child)
{
    int i;

    for (i = 0; i < AREA_CHILD_COUNT - 1 && area->children[i] != 0; i++) {
    }
    if (i < AREA_CHILD_COUNT - 1) {
        area->children[i] = child;
        area->children[i + 1] = 0;
    }
}

/* Adds an item, even if the area has one with this key already. */
void areaAddItem(Area *area, int key, void *value)
{
    int i;

    for (i = 0; i < AREA_KEY_COUNT - 1 && area->kinds[i] != 0; i++) {
    }
    if (i < AREA_KEY_COUNT - 1) {
        area->kinds[i] = key;
        area->kinds[i + 1] = 0;
        area->items[i] = value;
        area->items[i + 1] = 0;
    }
}

/* Sets the item of a key and returns the old one. */
void *areaSetItem(Area *area, int key, void *value)
{
    int i;
    void *old;

    if (area == 0) {
        return 0;
    }
    for (i = 0; area->kinds[i] != 0; i++) {
        if (area->kinds[i] == key) {
            old = area->items[i];
            area->items[i] = value;
            return old;
        }
    }
    if (i >= AREA_KEY_COUNT - 1) {
        return 0;
    }
    area->kinds[i] = key;
    area->kinds[i + 1] = 0;
    area->items[i] = value;
    area->items[i + 1] = 0;
    return 0;
}

/* What an area holds under a key ITEM_*, or 0. */
void *areaGetItem(const Area *area, int key)
{
    int i;

    if (area == 0) {
        return 0;
    }
    for (i = 0; area->kinds[i] != 0; i++) {
        if (area->kinds[i] == key) {
            return area->items[i];
        }
    }
    return 0;
}

Area *areaFindById(int id, Area *area)
{
    while (area != 0) {
        if (area->id == id) {
            return area;
        }
        area = area->next;
    }
    return 0;
}

int areaCountChildren(const Area *area)
{
    int i;

    if (area == 0) {
        return 0;
    }
    for (i = 0; area->children[i] != 0; i++) {
    }
    return i;
}

Area *areaGetChild(const Area *area, int index)
{
    return area->children[index];
}
