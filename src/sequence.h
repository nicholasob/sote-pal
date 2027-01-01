#ifndef SOTE_SEQUENCE_H
#define SOTE_SEQUENCE_H

extern short gSequenceOverlayKind;
extern char *gSequenceSubtitle;

void sequenceResetClip(int id, int clip, float start, float speed);
void actorSendToIdRange(int kind, int firstId, int lastId, void *message);

#endif
