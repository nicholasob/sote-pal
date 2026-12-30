#include "actor_update.h"

/*
 * Moves the header of every actor list from the level data to its fixed place in main memory and
 * enters the routines of its kind.
 */

/* The 38 installed lists have a 0x30 stride, with a pointer at offset 0x28.
 * guess: the three gaps have the same layout. The order of the 41 kinds in
 * the level directory differs from the order here. It cannot name the gaps. */
ActorList **D_80113E00;
ActorList D_80113E08;           /* 'Dfob' */
Actor *D_80113E30;
ActorList D_80113E38;           /* 'Dspt' */
Actor *D_80113E60;
ActorList D_80113E68;           /* 'Anim' */
Actor *D_80113E90;
ActorList D_80113E98;           /* 'Astr' */
Actor *D_80113EC0;
ActorList D_80113EC8;           /* 'AstF' */
Actor *D_80113EF0;
ActorList D_80113EF8;           /* 'Bike' */
Actor *D_80113F20;
ActorList D_80113F28;           /* 'Blok' */
Actor *D_80113F50;
ActorList D_80113F58;           /* guess: unused list between Blok and Bmap */
Actor *D_80113F80;              /* guess: its unused first actor */
ActorList D_80113F88;           /* 'Bmap' */
Actor *D_80113FB0;
ActorList D_80113FB8;           /* 'Boss' */
Actor *D_80113FE0;
ActorList D_80113FE8;           /* 'Boxx' */
Actor *D_80114010;
ActorList D_80114018;           /* guess: unused list between Boxx and Chor */
Actor *D_80114040;              /* guess: its unused first actor */
ActorList D_80114048;           /* 'Chor' */
Actor *D_80114070;
ActorList D_80114078;           /* 'Door' */
Actor *D_801140A0;
ActorList D_801140A8;           /* 'r2d2' */
Actor *D_801140D0;
ActorList D_801140D8;           /* 'Humn' */
Actor *D_80114100;
ActorList D_80114108;           /* 'Info' */
Actor *D_80114130;
ActorList D_80114138;           /* 'Misl' */
Actor *D_80114160;
ActorList D_80114168;           /* guess: uninstalled 'OutR' list between Misl and Patr */
Actor *D_80114190;              /* read at 0x8007F2A4 */
ActorList D_80114198;           /* 'Patr' */
Actor *D_801141C0;
ActorList D_801141C8;           /* 'Plat' */
Actor *D_801141F0;
ActorList D_801141F8;           /* 'PRBT' */
Actor *D_80114220;
ActorList D_80114228;           /* 'rbgn' */
Actor *D_80114250;
ActorList D_80114258;           /* 'Spdr' */
Actor *D_80114280;
ActorList D_80114288;           /* 'Stft' */
Actor *D_801142B0;
ActorList D_801142B8;           /* 'TTar' */
Actor *D_801142E0;
ActorList D_801142E8;           /* 'TxAn' */
Actor *D_80114310;
ActorList D_80114318;           /* 'TieF' */
Actor *D_80114340;
ActorList D_80114348;           /* 'Trop' */
Actor *D_80114370;
ActorList D_80114378;           /* 'ATAT' */
Actor *D_801143A0;
ActorList D_801143A8;           /* 'ATST' */
Actor *D_801143D0;
ActorList D_801143D8;           /* 'Gun!' */
Actor *D_80114400;
ActorList D_80114408;           /* 'Blst' */
Actor *D_80114430;
ActorList D_80114438;           /* 'Expl' */
Actor *D_80114460;
ActorList D_80114468;           /* 'EShd' */
Actor *D_80114490;
ActorList D_80114498;           /* 'Doly' */
Actor *D_801144C0;
ActorList D_801144C8;           /* 'Trak' */
Actor *D_801144F0;
ActorList D_801144F8;           /* 'Trai' */
Actor *D_80114520;
ActorList D_80114528;           /* 'TGun' */
Actor *D_80114550;
ActorList D_80114558;           /* 'HumT' */
Actor *D_80114580;
ActorList D_80114588;           /* 'TTrp' */
Actor *D_801145B0;

void func_8005B3B4(Actor *);
void func_8005B408(Actor *);
void func_8005B488(Actor *);
void func_8005B530(Actor *, void *, void *);
void func_80027E90(Actor *);
void func_8002829C(Actor *);
void func_80028354(Actor *);
void func_8002835C(Actor *, void *, void *);
void func_80028708(Actor *);
void func_80028768(Actor *);
void func_800288A8(Actor *);
void func_80028A3C(Actor *, void *, void *);
void func_80028F80(Actor *);
void func_80028FEC(Actor *);
void func_80029044(Actor *);
void func_800291F0(Actor *, void *, void *);
void func_800345F0(Actor *);
void func_800346C8(Actor *);
void func_80034A4C(Actor *);
void func_80034A7C(Actor *, void *, void *);
void func_8003CFDC(Actor *);
void func_8003D6DC(Actor *);
void func_8003D6E4(Actor *);
void func_8003D720(Actor *, void *, void *);
void func_80051A44(Actor *);
void func_80051D84(Actor *);
void func_800528E8(Actor *);
void func_80052B6C(Actor *, void *, void *);
void func_80054364(Actor *);
void func_80054564(Actor *);
void func_80054850(Actor *);
void func_800548A8(Actor *, void *, void *);
void func_800599E4(Actor *);
void func_80059F40(Actor *);
void func_8005AEF4(Actor *);
void func_8005B148(Actor *, void *, void *);
void func_8005C4C0(Actor *);
void func_8005FE50(Actor *);
void func_8005FE58(Actor *);
void func_8005FE60(Actor *, void *, void *);
void func_800638D0(Actor *);
void func_800638D8(Actor *);
void func_80063A80(Actor *);
void func_80063AC8(Actor *, void *, void *);
void func_80063E00(Actor *);
void func_80064048(Actor *);
void func_80064498(Actor *);
void func_800645B0(Actor *, void *, void *);
void func_8002A5FC(Actor *);
void func_8002B818(Actor *);
void func_80030BDC(Actor *);
void func_80030D48(Actor *, void *, void *);
void func_80070A40(Actor *);
void func_8007596C(Actor *);
void func_8007AAE0(Actor *);
void func_8007AC64(Actor *, void *, void *);
void func_8007D0A8(Actor *);
void func_8007DD88(Actor *);
void func_8007E414(Actor *);
void func_8007E4DC(Actor *, void *, void *);
void func_8007EA90(Actor *);
void func_8007F954(Actor *);
void func_80080784(Actor *);
void func_8008092C(Actor *, void *, void *);
void func_80080D4C(Actor *);
void func_80081560(Actor *);
void func_80081D58(Actor *);
void func_80081EA0(Actor *, void *, void *);
void func_800820A0(void);
void func_800820A8(Actor *);
void func_800822D0(Actor *);
void func_80082318(Actor *, void *, void *);
void func_80082CC0(Actor *);
void func_80084860(Actor *);
void func_80084DC4(Actor *);
void func_80084EF8(Actor *, void *, void *);
void func_80086158(Actor *);
void func_80086C68(Actor *);
void func_80086CB0(Actor *);
void func_80086D9C(Actor *, void *, void *);
void func_8008DA20(Actor *);
void func_800901E0(Actor *);
void func_8009240C(Actor *);
void func_8009271C(Actor *, void *, void *);
void func_80098540(Actor *);
void func_8009BBFC(Actor *);
void func_8009CE44(Actor *);
void func_8009D33C(Actor *, void *, void *);
void func_8009DE70(Actor *);
void func_8009DE78(Actor *);
void func_8009DE80(Actor *);
void func_8009DFB0(Actor *, void *, void *);
void func_8009E3C0(Actor *);
void func_8009E3C8(Actor *);
void func_8009E49C(Actor *);
void func_8009E574(Actor *, void *, void *);
void func_8009F4A8(Actor *);
void func_800A1CE8(Actor *);
void func_800A1F14(Actor *);
void func_800A20D4(Actor *, void *, void *);
void func_800A3060(Actor *);
void func_800A30D0(Actor *);
void func_800A35A8(Actor *);
void func_800A3680(Actor *, void *, void *);
void func_800A42A4(Actor *);
void func_800A45CC(Actor *);
void func_800A4A44(Actor *);
void func_800A4B40(Actor *, void *, void *);
void func_800A88D0(Actor *);
void func_800AB63C(Actor *);
void func_800AE630(Actor *);
void func_800AE724(Actor *, void *, void *);
void func_800AF9C0(Actor *);
void func_800AFE88(Actor *);
void func_800B08E0(Actor *);
void func_800B0A3C(Actor *, void *, void *);
void func_800B2B14(Actor *);
void func_800B3B10(Actor *);
void func_800B62F4(Actor *);
void func_800B6440(Actor *, void *, void *);
void func_800B7E2C(Actor *);
void func_800B8A8C(Actor *);
void func_800B8F00(Actor *);
void func_800B9180(Actor *, void *, void *);
void func_80056E10(Actor *);
void func_80057ABC(Actor *);
void func_80058598(Actor *);
void func_800586A8(Actor *, void *, void *);
void func_800673F0(Actor *);
void func_8006745C(Actor *, void *, void *);
void func_80068000(Actor *);
void func_800685E8(Actor *);
void func_80068A70(Actor *);
void func_80068B0C(Actor *, void *, void *);
void func_80034044(Actor *);
void func_8003404C(Actor *);
void func_80034390(Actor *);
void func_800344D4(Actor *, void *, void *);
void func_8006561C(Actor *);
void func_8006699C(Actor *);
void func_800671CC(Actor *);
void func_8006732C(Actor *, void *, void *);
void func_80061860(Actor *);
void func_80062B4C(Actor *);
void func_800636BC(Actor *);
void func_800636C4(Actor *, void *, void *);
void func_800A23E0(Actor *);
void func_800A23E8(Actor *);
void func_800A2CA4(Actor *);
void func_800A2CD4(Actor *, void *, void *);

/* Moves one list header and keeps its first actor for the file of that kind. */
#define MOVE_LIST(kind, header, first) \
    place = func_80011D70(kind); \
    header = **place; \
    *place = &header; \
    first = header.actors

/* guess: the list lookup and its caller share the file that starts after the padding. */
ActorList **func_80011D70(int kind)
{
    ActorList **entry = D_80113E00;

    while (*entry != 0 && (*entry)->kind != kind) {
        entry++;
    }
    return entry;
}

/* Keep the assignments on separate lines. IDO changes the order of stores
 * when all the fields are set together in a single macro expansion. */
void func_80011DB4(void)
{
    ActorList **place;

    MOVE_LIST('Dfob', D_80113E08, D_80113E30);
    D_80113E08.init = 0;
    D_80113E08.update = func_8005B3B4;
    D_80113E08.updateLate = func_8005B408;
    D_80113E08.draw = func_8005B488;
    D_80113E08.handler = func_8005B530;

    MOVE_LIST('Anim', D_80113E68, D_80113E90);
    D_80113E68.init = 0;
    D_80113E68.update = func_80027E90;
    D_80113E68.updateLate = func_8002829C;
    D_80113E68.draw = func_80028354;
    D_80113E68.handler = func_8002835C;

    MOVE_LIST('Astr', D_80113E98, D_80113EC0);
    D_80113E98.init = 0;
    D_80113E98.update = func_80028708;
    D_80113E98.updateLate = func_80028768;
    D_80113E98.draw = func_800288A8;
    D_80113E98.handler = func_80028A3C;

    MOVE_LIST('AstF', D_80113EC8, D_80113EF0);
    D_80113EC8.init = 0;
    D_80113EC8.update = func_80028F80;
    D_80113EC8.updateLate = func_80028FEC;
    D_80113EC8.draw = func_80029044;
    D_80113EC8.handler = func_800291F0;

    MOVE_LIST('Blok', D_80113F28, D_80113F50);
    D_80113F28.init = 0;
    D_80113F28.update = func_800345F0;
    D_80113F28.updateLate = func_800346C8;
    D_80113F28.draw = func_80034A4C;
    D_80113F28.handler = func_80034A7C;

    MOVE_LIST('Bmap', D_80113F88, D_80113FB0);
    D_80113F88.init = 0;
    D_80113F88.update = func_8003CFDC;
    D_80113F88.updateLate = func_8003D6DC;
    D_80113F88.draw = func_8003D6E4;
    D_80113F88.handler = func_8003D720;

    MOVE_LIST('Boss', D_80113FB8, D_80113FE0);
    D_80113FB8.init = 0;
    D_80113FB8.update = func_80051A44;
    D_80113FB8.updateLate = func_80051D84;
    D_80113FB8.draw = func_800528E8;
    D_80113FB8.handler = func_80052B6C;

    MOVE_LIST('Boxx', D_80113FE8, D_80114010);
    D_80113FE8.init = 0;
    D_80113FE8.update = func_80054364;
    D_80113FE8.updateLate = func_80054564;
    D_80113FE8.draw = func_80054850;
    D_80113FE8.handler = func_800548A8;

    MOVE_LIST('Chor', D_80114048, D_80114070);
    D_80114048.init = 0;
    D_80114048.update = func_800599E4;
    D_80114048.updateLate = func_80059F40;
    D_80114048.draw = func_8005AEF4;
    D_80114048.handler = func_8005B148;

    MOVE_LIST('Dspt', D_80113E38, D_80113E60);
    D_80113E38.init = 0;
    D_80113E38.update = func_8005C4C0;
    D_80113E38.updateLate = func_8005FE50;
    D_80113E38.draw = func_8005FE58;
    D_80113E38.handler = func_8005FE60;

    MOVE_LIST('Door', D_80114078, D_801140A0);
    D_80114078.init = 0;
    D_80114078.update = func_800638D0;
    D_80114078.updateLate = func_800638D8;
    D_80114078.draw = func_80063A80;
    D_80114078.handler = func_80063AC8;

    MOVE_LIST('r2d2', D_801140A8, D_801140D0);
    D_801140A8.init = 0;
    D_801140A8.update = func_80063E00;
    D_801140A8.updateLate = func_80064048;
    D_801140A8.draw = func_80064498;
    D_801140A8.handler = func_800645B0;

    MOVE_LIST('Bike', D_80113EF8, D_80113F20);
    D_80113EF8.init = 0;
    D_80113EF8.update = func_8002A5FC;
    D_80113EF8.updateLate = func_8002B818;
    D_80113EF8.draw = func_80030BDC;
    D_80113EF8.handler = func_80030D48;

    MOVE_LIST('Humn', D_801140D8, D_80114100);
    D_801140D8.init = 0;
    D_801140D8.update = func_80070A40;
    D_801140D8.updateLate = func_8007596C;
    D_801140D8.draw = func_8007AAE0;
    D_801140D8.handler = func_8007AC64;

    MOVE_LIST('Info', D_80114108, D_80114130);
    D_80114108.init = 0;
    D_80114108.update = func_8007D0A8;
    D_80114108.updateLate = func_8007DD88;
    D_80114108.draw = func_8007E414;
    D_80114108.handler = func_8007E4DC;

    MOVE_LIST('Misl', D_80114138, D_80114160);
    D_80114138.init = 0;
    D_80114138.update = func_8007EA90;
    D_80114138.updateLate = func_8007F954;
    D_80114138.draw = func_80080784;
    D_80114138.handler = func_8008092C;

    MOVE_LIST('Patr', D_80114198, D_801141C0);
    D_80114198.init = 0;
    D_80114198.update = func_80080D4C;
    D_80114198.updateLate = func_80081560;
    D_80114198.draw = func_80081D58;
    D_80114198.handler = func_80081EA0;

    MOVE_LIST('Plat', D_801141C8, D_801141F0);
    D_801141C8.init = 0;
    /* PAL passes the actor in a0 to this empty function. Calling through
     * the converted pointer depends on this ABI. See docs/facts.md. */
    D_801141C8.update = (ActorRoutine)func_800820A0;
    D_801141C8.updateLate = func_800820A8;
    D_801141C8.draw = func_800822D0;
    D_801141C8.handler = func_80082318;

    MOVE_LIST('PRBT', D_801141F8, D_80114220);
    D_801141F8.init = 0;
    D_801141F8.update = func_80082CC0;
    D_801141F8.updateLate = func_80084860;
    D_801141F8.draw = func_80084DC4;
    D_801141F8.handler = func_80084EF8;

    MOVE_LIST('rbgn', D_80114228, D_80114250);
    D_80114228.init = 0;
    D_80114228.update = func_80086158;
    D_80114228.updateLate = func_80086C68;
    D_80114228.draw = func_80086CB0;
    D_80114228.handler = func_80086D9C;

    MOVE_LIST('Spdr', D_80114258, D_80114280);
    D_80114258.init = 0;
    D_80114258.update = func_8008DA20;
    D_80114258.updateLate = func_800901E0;
    D_80114258.draw = func_8009240C;
    D_80114258.handler = func_8009271C;

    MOVE_LIST('Stft', D_80114288, D_801142B0);
    D_80114288.init = 0;
    D_80114288.update = func_80098540;
    D_80114288.updateLate = func_8009BBFC;
    D_80114288.draw = func_8009CE44;
    D_80114288.handler = func_8009D33C;

    MOVE_LIST('TTar', D_801142B8, D_801142E0);
    D_801142B8.init = 0;
    D_801142B8.update = func_8009DE70;
    D_801142B8.updateLate = func_8009DE78;
    D_801142B8.draw = func_8009DE80;
    D_801142B8.handler = func_8009DFB0;

    MOVE_LIST('TxAn', D_801142E8, D_80114310);
    D_801142E8.init = 0;
    D_801142E8.update = func_8009E3C0;
    D_801142E8.updateLate = func_8009E3C8;
    D_801142E8.draw = func_8009E49C;
    D_801142E8.handler = func_8009E574;

    MOVE_LIST('TieF', D_80114318, D_80114340);
    D_80114318.init = 0;
    D_80114318.update = func_8009F4A8;
    D_80114318.updateLate = func_800A1CE8;
    D_80114318.draw = func_800A1F14;
    D_80114318.handler = func_800A20D4;

    MOVE_LIST('Trai', D_801144F8, D_80114520);
    D_801144F8.init = 0;
    D_801144F8.update = func_800A3060;
    D_801144F8.updateLate = func_800A30D0;
    D_801144F8.draw = func_800A35A8;
    D_801144F8.handler = func_800A3680;

    MOVE_LIST('TGun', D_80114528, D_80114550);
    D_80114528.init = 0;
    D_80114528.update = func_800A42A4;
    D_80114528.updateLate = func_800A45CC;
    D_80114528.draw = func_800A4A44;
    D_80114528.handler = func_800A4B40;

    MOVE_LIST('HumT', D_80114558, D_80114580);
    D_80114558.init = 0;
    D_80114558.update = func_800A88D0;
    D_80114558.updateLate = func_800AB63C;
    D_80114558.draw = func_800AE630;
    D_80114558.handler = func_800AE724;

    MOVE_LIST('TTrp', D_80114588, D_801145B0);
    D_80114588.init = 0;
    D_80114588.update = func_800AF9C0;
    D_80114588.updateLate = func_800AFE88;
    D_80114588.draw = func_800B08E0;
    D_80114588.handler = func_800B0A3C;

    MOVE_LIST('Trop', D_80114348, D_80114370);
    D_80114348.init = 0;
    D_80114348.update = func_800B2B14;
    D_80114348.updateLate = func_800B3B10;
    D_80114348.draw = func_800B62F4;
    D_80114348.handler = func_800B6440;

    MOVE_LIST('ATAT', D_80114378, D_801143A0);
    D_80114378.init = 0;
    D_80114378.update = func_800B7E2C;
    D_80114378.updateLate = func_800B8A8C;
    D_80114378.draw = func_800B8F00;
    D_80114378.handler = func_800B9180;

    MOVE_LIST('ATST', D_801143A8, D_801143D0);
    D_801143A8.init = 0;
    D_801143A8.update = func_80056E10;
    D_801143A8.updateLate = func_80057ABC;
    D_801143A8.draw = func_80058598;
    D_801143A8.handler = func_800586A8;

    MOVE_LIST('EShd', D_80114468, D_80114490);
    D_80114468.init = 0;
    D_80114468.update = func_800673F0;
    D_80114468.updateLate = 0;
    D_80114468.draw = 0;
    D_80114468.handler = func_8006745C;

    MOVE_LIST('Gun!', D_801143D8, D_80114400);
    D_801143D8.init = 0;
    D_801143D8.update = func_80068000;
    D_801143D8.updateLate = func_800685E8;
    D_801143D8.draw = func_80068A70;
    D_801143D8.handler = func_80068B0C;

    MOVE_LIST('Blst', D_80114408, D_80114430);
    D_80114408.init = 0;
    D_80114408.update = func_80034044;
    D_80114408.updateLate = func_8003404C;
    D_80114408.draw = func_80034390;
    D_80114408.handler = func_800344D4;

    MOVE_LIST('Expl', D_80114438, D_80114460);
    D_80114438.init = 0;
    D_80114438.update = func_8006561C;
    D_80114438.updateLate = func_8006699C;
    D_80114438.draw = func_800671CC;
    D_80114438.handler = func_8006732C;

    MOVE_LIST('Doly', D_80114498, D_801144C0);
    D_80114498.init = 0;
    D_80114498.update = func_80061860;
    D_80114498.updateLate = func_80062B4C;
    D_80114498.draw = func_800636BC;
    D_80114498.handler = func_800636C4;

    MOVE_LIST('Trak', D_801144C8, D_801144F0);
    D_801144C8.init = 0;
    D_801144C8.update = func_800A23E0;
    D_801144C8.updateLate = func_800A23E8;
    D_801144C8.draw = func_800A2CA4;
    D_801144C8.handler = func_800A2CD4;
}
