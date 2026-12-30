#include "os/processor.h"
#include "sound.h"

#define AL_EVTQ_END 0x7FFFFFFF

extern void func_800CDAD0(void *src, void *dst, int len);

void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta)
{
    ALEventListItem *item;
    ALEventListItem *nextItem;
    Link *node;
    int postAtEnd = 0;
    int mask;

    mask = func_800C85A0(1);

    item = (ALEventListItem *)evtq->freeList.next;
    if (!item) {
        func_800C85A0(mask);
        return;
    }

    func_800BE880(&item->node);
    func_800CDAD0(evt, &item->evt, sizeof(ALEvent));

    if (delta == AL_EVTQ_END) {
        postAtEnd = -1;
    }

    for (node = &evtq->allocList; node != 0; node = node->next) {
        if (!node->next) {
            if (postAtEnd) {
                item->delta = 0;
            } else {
                item->delta = delta;
            }
            func_800BE8B0(&item->node, node);
            break;
        } else {
            nextItem = (ALEventListItem *)node->next;
            if (delta < nextItem->delta) {
                item->delta = delta;
                nextItem->delta -= delta;
                func_800BE8B0(&item->node, node);
                break;
            }
            delta -= nextItem->delta;
        }
    }

    func_800C85A0(mask);
}

void func_800C7C6C(ALEventQueue *evtq)
{
    Link *thisNode;
    Link *nextNode;
    int mask;

    mask = func_800C85A0(1);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        func_800BE880(thisNode);
        func_800BE8B0(thisNode, &evtq->freeList);
        thisNode = nextNode;
    }

    func_800C85A0(mask);
}

void func_800C7BC0(ALEventQueue *evtq, short type)
{
    Link *thisNode;
    Link *nextNode;
    ALEventListItem *thisItem;
    ALEventListItem *nextItem;
    int mask;

    mask = func_800C85A0(1);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        thisItem = (ALEventListItem *)thisNode;
        nextItem = (ALEventListItem *)nextNode;
        if (thisItem->evt.type == type) {
            if (nextItem) {
                nextItem->delta += thisItem->delta;
            }
            func_800BE880(thisNode);
            func_800BE8B0(thisNode, &evtq->freeList);
        }
        thisNode = nextNode;
    }

    func_800C85A0(mask);
}
