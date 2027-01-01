#include "sound.h"
#include "os/processor.h"

/* Sentinel delta that appends an event to the tail of the queue. */
#define AL_EVTQ_END 0x7FFFFFFF

/* Puts an event into the queue by its time, with interrupts off. Each delta is the wait after the event before. */
void audioEventQueuePost(ALEventQueue *evtq, ALEvent *evt, int delta)
{
    ALEventListItem *item;
    ALEventListItem *nextItem;
    Link *node;
    int postAtEnd = 0;
    int mask;

    mask = interruptsSetMask(CPU_INTR_MASK_NONE);

    item = (ALEventListItem *)evtq->freeList.next;
    if (!item) {
        interruptsSetMask(mask);
        return;
    }

    audioLinkRemove(&item->node);
    audioCopyBytes(evt, &item->evt, sizeof(ALEvent));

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
            audioLinkInsert(&item->node, node);
            break;
        } else {
            nextItem = (ALEventListItem *)node->next;
            if (delta < nextItem->delta) {
                item->delta = delta;
                nextItem->delta -= delta;
                audioLinkInsert(&item->node, node);
                break;
            }
            delta -= nextItem->delta;
        }
    }

    interruptsSetMask(mask);
}

/* Cancels all pending events in the queue by returning every node to freeList. */
void audioEventQueueClear(ALEventQueue *evtq)
{
    Link *thisNode;
    Link *nextNode;
    int mask;

    mask = interruptsSetMask(CPU_INTR_MASK_NONE);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        audioLinkRemove(thisNode);
        audioLinkInsert(thisNode, &evtq->freeList);
        thisNode = nextNode;
    }

    interruptsSetMask(mask);
}

/* Removes all pending events of the given type while preserving later events' relative timing. */
void audioEventQueueFlushType(ALEventQueue *evtq, short type)
{
    Link *thisNode;
    Link *nextNode;
    ALEventListItem *thisItem;
    ALEventListItem *nextItem;
    int mask;

    mask = interruptsSetMask(CPU_INTR_MASK_NONE);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        thisItem = (ALEventListItem *)thisNode;
        nextItem = (ALEventListItem *)nextNode;
        if (thisItem->evt.type == type) {
            if (nextItem) {
                nextItem->delta += thisItem->delta;
            }
            audioLinkRemove(thisNode);
            audioLinkInsert(thisNode, &evtq->freeList);
        }
        thisNode = nextNode;
    }

    interruptsSetMask(mask);
}
