#include "area.h"

/* guess: defined with the functions on area records. This object has the only text between
 * the neighboring .data sections that is about areas. None of the functions reads the head. */
Area *D_800D5AB0 = 0;

/* Sets what follows a record. Without a record the list begins with the other one. */
Area *func_80018EE0(Area *record, Area *next)
{
    if (record == 0) {
        return next;
    }
    record->next = next;
    return record;
}

void func_80018EFC(Area *record, Area *item)
{
    int i;

    for (i = 0; i < AREA_CHILD_COUNT - 1 && record->children[i] != 0; i++) {
    }
    if (i < AREA_CHILD_COUNT - 1) {
        record->children[i] = item;
        record->children[i + 1] = 0;
    }
}

void func_80018F4C(Area *record, int key, void *value)
{
    int i;

    for (i = 0; i < AREA_KEY_COUNT - 1 && record->kinds[i] != 0; i++) {
    }
    if (i < AREA_KEY_COUNT - 1) {
        record->kinds[i] = key;
        record->kinds[i + 1] = 0;
        record->items[i] = value;
        record->items[i + 1] = 0;
    }
}

/* Sets the value of a key and returns the old one. */
void *func_80018FA8(Area *record, int key, void *value)
{
    int i;
    void *old;

    if (record == 0) {
        return 0;
    }
    for (i = 0; record->kinds[i] != 0; i++) {
        if (record->kinds[i] == key) {
            old = record->items[i];
            record->items[i] = value;
            return old;
        }
    }
    if (i >= AREA_KEY_COUNT - 1) {
        return 0;
    }
    record->kinds[i] = key;
    record->kinds[i + 1] = 0;
    record->items[i] = value;
    record->items[i + 1] = 0;
    return 0;
}

void *func_80019038(const Area *record, int key)
{
    int i;

    if (record == 0) {
        return 0;
    }
    for (i = 0; record->kinds[i] != 0; i++) {
        if (record->kinds[i] == key) {
            return record->items[i];
        }
    }
    return 0;
}

Area *func_80019094(int id, Area *record)
{
    while (record != 0) {
        if (record->id == id) {
            return record;
        }
        record = record->next;
    }
    return 0;
}

int func_800190C4(const Area *record)
{
    int i;

    if (record == 0) {
        return 0;
    }
    for (i = 0; record->children[i] != 0; i++) {
    }
    return i;
}

Area *func_80019108(const Area *record, int index)
{
    return record->children[index];
}
