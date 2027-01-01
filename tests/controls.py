"""Positive and negative controls for tools/check.py. Never edit src/ during a test."""
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import re
import struct
import tempfile

from rom import ROOT, BUILD, BOOT, MAIN
from quotes import addressed, named
from geometry import exercise
from controller import exercise as exercise_controller
from resources import exercise as exercise_resources
import saves
import startup
import linked
import pakcalls
import weapons
import wholecalls
import actioncalls
import actor_sizes
import audio_sizes
import boxcalls
import channelcalls
import clockcalls
import voicegraph
import widefloatcalls
import coldpad
import displaycalls
import dmacalls
import contacts
import taskcalls
import framecalls
import framequeue
import overlaycalls
import tiefirecalls
import keylayouts
import fxcalls
import firstboot
import bootchain
import mainpad
import prefirst
import levelfirst
import levelsupply
import raypair
import glyphcalls
import lightcalls
import gunturns
import sightboard
import probecalls
import shotedges
import camerafixed
import closecamera
import gladview
import bossarms
import bossentry
import towbend
import listcalls
import matrixcalls
import splinecalls
import radarcalls
import cablecalls
import vicalls
import snapcalls
import nodecalls
import placecalls
import platformcalls
import racecalls
import ringcalls
import routecalls
import scene_detail
import surfacecalls
import stepcalls
import optioncalls
import pausecalls
import pushcalls
import levelpi
import os_calls
import contexts
import processor
from pools import mixed_pool
from relocations import relocation_controls, wide_loads
from inline_helpers import inline_controls, inline_rejections
from inline_units import inline_units
from sections import linker_addresses, mapping


# Name, token(s) in the function, replacement, expected diagnostic. Empty means a word diff.
CASES = [
    ("func_80070934", "func_8006AA8C(human);", "func_8006AA8C(0);", ""),
    ("func_8003EDD0", "D_800DF714 >= LOAD_ARM_SEQUENCE_LENGTH", "D_800DF714 > LOAD_ARM_SEQUENCE_LENGTH", ""),
    ("func_8004F858", "D_800DE728.descent * -8.0f", "D_800DE728.descent * -13.0f", ""),
    # An item ID remains a valid selector after a rename. IDO's linker can
    # only resolve the actual name of the function in the other object.
    ("func_8009AE38", "mat4PreMultiply(ship->matrix, rotMat)", "func_8000F8D4(ship->matrix, rotMat)",
     "obsolete reference func_8000F8D4, use mat4PreMultiply"),
    # IDO keeps this literal even though no direct load uses this copy.
    ("func_80030FF0", "dust = 0.6f;", "dust = 0.7f;", "literal differs at 800EB791"),
    # Each region can have several source layouts. Omitting it changes live offsets.
    ("func_80028708", "unsigned char unused44[0x34];", "", ""),
    ("func_80028708", "unsigned char unused18[0x20];", "", ""),
    ("func_8001C0A4", "unsigned char unusedD4[0x10];", "", ""),
    ("func_8001C0A4", "unsigned char unused18[0xA4];", "", ""),
    ("func_80021190", "unsigned char unused[0x200];", "", ""),
    ("func_800AF074", "unsigned char unused[0x88];", "", ""),
    ("func_800B1EE4", "unsigned char unused90[0x1C];", "", ""),
    ("func_800B1EE4", "unsigned char unused[0x6C];", "", ""),
    ("func_80040478", "unsigned char unused2C8[4];", "", ""),
    ("func_80040478", "unsigned char unused2B8[4];", "", ""),
    ("func_80040478", "unsigned char unused280[32];", "", ""),
    ("func_80040478", "unsigned char unused264[4];", "", ""),
    # Remove just the condition. An empty compound statement remains, with no side effects.
    ("func_8004A1B0", "else if (tasks->flatDistance <= tasks->goalRadius) {", "{", ""),
    ("func_80086C68", "if (state == GUN_SEARCH) {", "{", ""),
    ("func_8003E168", "if (highDistance >= 0.0f) {", "{", ""),
    ("func_800B20C0", "if (hitActor != 0) {", "{", ""),
    ("func_800BBBE4", "if (numLights != 1) {", "{", ""),
    ("func_800BD740", "D_800E90C0 < AREA_LIMIT", "D_800E90C0 <= AREA_LIMIT", ""),
    ("func_800BD864", "D_80194618[i].bottom + 1", "D_80194618[i].bottom + 2", ""),
    ("func_800620C4", "if (checkedAbove) {", "{", ""),
    ("func_80087B00", "if (DOT3(direction, forward) > 0.0) {", "{", ""),
    ("func_800620C4", "if (place[2] < height)", "if (place[2] <= height)", ""),
    ("func_80084860", "if (probe->state == PROBE_MOVE) {", "{", ""),
    ("func_80084860", "if ((*waypoint)[0] == position[0] && (*waypoint)[1] == position[1]) {", "{", ""),
    ("func_80084860", "if (distance < probe->reach)", "if (distance <= probe->reach)", ""),
    ("func_80084860", "probe->place = nextPlace", "probe->place = place", ""),
    ("func_80019120", "IDLE_STACK_SIZE, PRIORITY_MAIN", "IDLE_STACK_SIZE, PRIORITY_MAIN + 1", ""),
    ("func_800191BC", "D_800D5B60 == 0", "D_800D5B60 != 0", ""),
    ("func_800C0690", "pifdata | PIF_BOOT_TERMINATE", "pifdata | 4", ""),
    ("func_800C1650", "func_800C0950(EVENT_VI,", "func_800C0950(EVENT_AI,", ""),
    ("func_8001972C", "if (size > 0) {", "if (size > 1) {", ""),
    ("func_80019CF0", "index >= count", "index > count", ""),
    ("func_80019CF0", "(count + index) * 4 + 0x14", "(count + index) * 4 + 0x10", ""),
    ("func_80019DE4", "size + 31", "size + 30", ""),
    ("func_800C1C80", "func_800CB160();", "", ""),
    ("func_800CB160", "if (!D_800E9EA0)", "if (D_800E9EA0)", ""),
    ("func_800C99E0", "D_80000308 | address", "0x10000000 | address", ""),
    ("func_800C99E0", "status & CART_BUSY", "status & 1", ""),
    ("func_80014550", "found = i;", "found = i + 1;", ""),
    ("func_800147C4", "D_800D3F38 = CHEAT_COUNT - 1;", "D_800D3F38 = CHEAT_COUNT - 2;", ""),
    ("func_800147C4", "D_800DDE34 = (D_800D402C > 0.5)", "D_800DDE34 = (D_800D402C >= 0.5)", ""),
    ("func_800147C4", "D_800D3EEC < PAUSE_QUIT_NO", "D_800D3EEC < PAUSE_RESUME", ""),
    ("func_80013F84", "i < sizeof(D_800D3FC4)", "i < sizeof(D_800D3FC4) - 1", ""),
    ("func_8000D830", "D_800D3E70 = &D_800D3908", "D_800D3E70 = &D_800D33D0", ""),
    ("func_8000D948", "stepS = 1024.0f / scaleX", "stepS = 512.0f / scaleX", ""),
    ("func_8000E054", "x + advance > TEXT_RIGHT", "x + advance >= TEXT_RIGHT", ""),
    ("func_8000E054", "startX - width / 2", "startX - width / 3", ""),
    ("func_8003B95C", "D_800DE150 = MENU_OPTION_ROWS - 1", "D_800DE150 = OPTION_ROWS - 1", ""),
    ("func_800147C4", "D_800DE150 = OPTION_ROWS - 1", "D_800DE150 = MENU_OPTION_ROWS - 1", ""),
    ("func_8003B95C", "OPTION_OF_LINE >= 15", "OPTION_OF_LINE >= 16", ""),
    ("func_8003CFDC", "D_800DE2B8 = D_800DE280;", "D_800DE2B8 = MENU_PAGE_TITLE;", ""),
    ("func_8001B2E8", "if (!D_8018BD5C)", "if (D_8018BD5C < 0)", ""),
    ("func_8001B2E8", "if (!D_8013E4E6)", "if (D_8013E4E6)", ""),
    ("func_8001B1B4", "window += WINDOW;", "window += WINDOW - 1;", ""),
    ("func_80061860", "step->value.limit < dolly->time", "step->value.limit <= dolly->time", ""),
    ("func_80061860", "distanceSquared < step->value.limit", "distanceSquared <= step->value.limit", ""),
    ("func_80061860", "distanceSquared > step->value.limit", "distanceSquared >= step->value.limit", ""),
    ("func_80061860", "dolly->step = step->number;", "dolly->step = step->number + 1;", ""),
    ("func_80061860", "dolly->flags & DOLLY_STEPS", "dolly->flags & DOLLY_OFF", ""),
    ("func_8000987C", "D_800D1380[index].active = 1;", "D_800D1380[index].active = 2;", ""),
    ("func_80028610", "asteroid->pathPoint = -1;", "asteroid->pathPoint = -2;", ""),
    ("func_80028610", "asteroid->strength = 25;", "asteroid->strength = 24;", ""),
    ("func_8005B148", "COPY3(turret->viewPose.angles, turret->pose.angles);", "COPY3(turret->gun[0], turret->pose.angles);", ""),
    ("func_80028A3C", "asteroid->pathPoint = ((TurretMessage *)message)->value.number;", "asteroid->pathPoint = message->shot.hit.kind;", ""),
    ("func_80028A3C", "case MESSAGE_PATH_PASSED:\n        asteroid->active = 0;", "case MESSAGE_PATH_PASSED:\n        asteroid->type = 0;", ""),
    ("func_8009D33C", "ship->turret->path.points[0]", "ship->turret->path.points[1]", ""),
    ("func_8009D33C", "((AsteroidCheckMessage *)message)->pathPoint", "((short *)message)[5]", ""),
    ("func_80011DB4", "D_80114048.handler = func_8005B148;", "D_80114048.handler = func_80028A3C;", ""),
    ("func_80011DB4", "MOVE_LIST(KIND_SHIP, D_80114288, D_801142B0);", "MOVE_LIST(KIND_SHIP, D_80114288, D_80114190);", ""),
    ("func_80087060", "MESSAGE_TRIP", "'trip'", ""),
    ("func_800870E8", ">= CABLE_POINTS", "> CABLE_POINTS", ""),
    ("func_800870E8", "D_800E2F0C += direction", "D_800E2F0C -= direction", ""),
    ("func_800870E8", "* 0.5;", "* 0.25;", ""),
    ("func_80087464", "> 54.0f", ">= 54.0f", ""),
    ("func_80087464", "length < CABLE_LENGTH", "length <= CABLE_LENGTH", ""),
    ("func_8001C244", "width * height > D_800D5C08", "width * height >= D_800D5C08", ""),
    ("func_8001C2F0", "func_800C3140(FEATURE_DIVOT_ON);", "func_800C3140(FEATURE_DIVOT_OFF);", ""),
    ("func_8001C2F0", "depth >> 3)", "depth >> 2)", ""),
    ("func_8009D33C", "D_800E2FB0 < SHIP_RADAR_LIMIT", "D_800E2FB0 < SHIP_RADAR_LIMIT - 1", ""),
    ("func_8009D33C", "D_8018FB38[i].distSq > maxDist", "D_8018FB38[i].distSq >= maxDist", ""),
    ("func_8009D33C", "target->distSq < maxDist", "target->distSq <= maxDist", ""),
    ("func_8009271C", "D_800E2C74 < PINGS", "D_800E2C74 < PINGS - 1", ""),
    ("func_8001C548", "mat4Transform4(weight, power, D_800D5C64);", "mat4Transform4(weight, power, D_800D5CA4);", ""),
    ("func_8001CDC8", "mat4SetRowVec3(out, 1, curve.tangent);", "mat4SetRowVec3(out, 2, curve.tangent);", ""),
    ("func_8001CDC8", "CURVE_TANGENT, 0.001f, follower->points", "CURVE_TANGENT, 0.999f, follower->points", ""),
    ("func_8001A2F4", "slotWord = i * fileWords;", "slotWord = index * fileWords;", ""),
    ("func_80034B7C", "block->low[1] + block->low[1]", "block->low[1] + block->high[1]", ""),
    ("func_8004011C", ".links[j] = link - 1;", ".links[j] = link;", ""),
    ("func_800553E8", "baseScale = 1.5f;", "baseScale = 1.0f;", ""),
    ("func_80018088", "SAMPLE_CHANNEL(goal, to);", "SAMPLE_CHANNEL(goal, from);", ""),
    ("func_80018088", "|| (goal->info->flags & CHANNEL_NO_BLEND)", "&& (goal->info->flags & CHANNEL_NO_BLEND)", ""),
    ("func_800C05C8", "remainder += divisor;", "remainder -= divisor;", ""),
    ("func_800C0568", "unsigned short divisor", "short divisor", ""),
    ("vec3Negate", "-v[2]", "v[2]", ""),
    ("vec3Scale", "v[2] * scale", "v[1] * scale", ""),
    ("vec3Set", "v[2] = z;", "", ""),
    ("vec3Subtract", "a[0] - b[0]", "b[0] - a[0]", ""),
    ("vec3Equal", "return 1;", "return 2;", ""),
    ("vec2Normalize", "length >=", "length >", ""),
    ("vec2Normalize", "0.0001f", "0.0002f", "literal differs"),
    ("vec3Normalize", "0.0001f", "0.001f", "literal differs"),
    ("vec3Normalize", "vec3Length(v)", "vec2Length(v)", ""),
    ("vec3Length", "return sqrtf(", "extern float other(float); return other(", "unmapped symbol"),
    ("vec3Add", "vec3Add(", "otherAdd(", "missing function"),
    ("mat4Multiply", "COPY_MATRIX(right, b)", "COPY_MATRIX(right, a)", ""),
    ("mat4Copy", "i < 4", "i < 3", ""),
    ("mat4SetRowVec3", "m[row][2]", "m[row][3]", ""),
    ("mat4TransformPoint", "m[3][2]", "m[3][0]", ""),
    ("mat4Transform4", "out[3] = result[3];", "out[3] = result[2];", ""),
    ("vec4Set", "v[3] = w;", "v[3] = ;", "compiler exit"),
    ("sinCosDegrees", "180.0", "181.0", "literal differs"),
    ("asinDegrees", "0.047446f", "0.047445f", "literal differs"),
    ("acosDegrees", "90.0f", "80.0f", ""),
    ("atan2Degrees", "0.063235f", "0.063234f", "literal differs"),
    ("decodeLzss", "int pos = 1;", "int pos = 2;", ""),
    ("initHuffman", "D_80001BF8[i] = 1", "D_80001BF8[i] = 2", ""),
    ("updateHuffman", "HUFFMAN_MAX_WEIGHT", "HUFFMAN_MAX_WEIGHT / 2", ""),
    ("rebuildHuffman", "(D_80001BF8[i] + 1) / 2", "D_80001BF8[i] / 2", ""),
    ("decodeHuffmanLzss", "node - (LITERAL_COUNT - MIN_MATCH_LENGTH)",
     "node - (LITERAL_COUNT - MIN_MATCH_LENGTH - 1)", ""),
    ("loadMain", "start - 0xC00", "start - 0xC04", ""),
    ("func_800BE940", "mq->msgCount = msgCount;", "mq->msgCount = 1;", ""),
    ("func_800C1FC0", "state |= STATE_SWAP_BUFFER", "state |= STATE_BLACK", ""),
    ("func_800BE880", "ln->next->prev = ln->prev", "ln->next->prev = ln", ""),
    ("func_800197D8", "(int)D_007E75D0 - (int)D_007BD4E0", "(int)D_007BD4E0 - (int)D_007E75D0", ""),
    ("func_800145D4", "button[PAD_C_LEFT]", "button[PAD_C_RIGHT]", ""),
    ("func_8001ADBC", "D_8018BD6C++;", "D_8018BD6C += 2;", ""),
    ("func_800199E4", "level->entryColor[i].blue", "level->entryColor[i].green", ""),
]

# Changes outside a procedure can leave its machine instructions unchanged.
STORAGE = [
    ("func_80014550", "D_80114698[112]", "D_80114698[108]", ".bss alignment differs in src/save_and_input.c"),
    ("func_80014550", "D_80114698[112]", "D_80114698[116]", "object outside .bss: D_80114708"),
    ("func_8007EA90", "int D_800E2B98 = 0;", "", "unmapped definition D_800E2B9C at 800E2B98"),
    ("func_8007EA90", "int D_800E2B90 = 0;", "int D_800E2B90 = 1;", ".data differs at 800E2B93"),
    ("func_80070A40", "int D_800E22A8[5] = { 0 };", "", "unmapped definition D_800E22BC at 800E22A8"),
    ("func_80070A40", "D_800E22A8[5] = { 0 }", "D_800E22A8[5] = { 1 }", ".data differs at 800E22AB"),
    ("func_80070A40", "float D_800E28D0 = 0.0f;", "", "unmapped definition D_800E28D4 at 800E28D0"),
    ("func_80070A40", "D_800E28D0 = 0.0f", "D_800E28D0 = 1.0f", ".data differs at 800E28D0"),
    ("func_80075750", "float D_800E292C[2] = { 1.0f, 1.0f };", "", "unmapped definition D_800E2934 at 800E292C"),
    ("func_80075750", "D_800E292C[2] = { 1.0f, 1.0f }", "D_800E292C[2] = { 1.0f, 0.0f }", ".data differs at 800E2930"),
    ("func_80035A00", "short D_8018D4F8;", "", "unmapped definition D_8018D4FA at 8018D4F8"),
    ("func_8008C8D0", "Vec3 D_8018FA78[CABLE_POINTS + 1];", "Vec3 D_8018FA78[CABLE_POINTS];", ".bss size differs"),
    ("func_800A6B60", "D_800E6810 = 100.0f", "D_800E6810 = 50.0f", ".data differs at 800E6811"),
    ("func_800AEC60", "D_800E6D00[] = { 3.0f", "D_800E6D00[] = { 4.0f", ".data differs at 800E6D01"),
    ("func_800AEC60", "D_800E6D10 = 0.0f", "D_800E6D10 = 1.0f", ".data differs at 800E6D10"),
    ("func_800AEC60", "D_800E6D14 = 0.0f", "D_800E6D14 = -1.0f", ".data differs at 800E6D14"),
    ("func_8002B818", "D_8018D1A0[0x20];", "D_8018D1A0[0x18];", "unmapped definition D_8018D1C0 at 8018D1B8"),
    ("func_8002B818", "D_8018D1E0[0x10];", "D_8018D1E0[0x08];", "unmapped definition D_8018D1F0 at 8018D1E8"),
    ("func_8004F858", "int D_800DF818 = 0;", "", "unmapped definition D_800DF820 at 800DF81C"),
    ("func_8004F858", "int D_800DF818 = 0;", "int D_800DF818 = 1;", ".data differs at 800DF81B"),
    ("func_8004F858", "D_800DF834[] = { 200.0f,", "D_800DF834[] = { 201.0f,", ".data differs at 800DF835"),
    ("func_800626B0", "float D_800E17C0[3] = { 0.0f, 0.0f, 0.0f };", "", "unmapped definition D_800E17CC at 800E17C0"),
    ("func_800626B0", "D_800E17C0[3] = { 0.0f, 0.0f, 0.0f };", "D_800E17C0[3] = { 0.0f, 0.0f, 1.0f };", ".data differs at 800E17C8"),
    # Renaming a private definition and its uses can leave all linked bytes intact.
    ("func_8002B818", "D_800DE0B4", "D_800DE0B0", "private definition D_800DE0B0 at 800DE0B4"),
    ("func_8000C820", "int D_800D13B0 = 0", "int D_800D13B0 = 1", ".data differs at 800D13B3"),
    ("func_800A23E8", "D_800E3260 = 50.0f", "D_800E3260 = 51.0f", ".data differs at 800E3261"),
    ("func_800CCA88", "D_80197D60[256]", "D_80197D60[248]", "unmapped definition D_80197E60"),
    ("func_800CCA88", "D_80197D60[256]", "D_80197D60[257]", "object outside .bss: D_80197E60"),
    ("func_800CCC70", "D_800E9EC4 = 1", "D_800E9EC4 = 0", ".data differs at 800E9EC7"),
    ("func_80070A40", "short D_800E28D4 = 0", "short D_800E28D4 = 1", ".data differs at 800E28D5"),
    ("func_8007AC64", "D_800E2244 = -1.0f", "D_800E2244 = 1.0f", ".data differs at 800E2244"),
    ("func_800C0690", "D_800E90F8 = 0", "D_800E90F8 = 1", ".data differs at 800E90FB"),
    ("func_800088A0", "{ 16, 1, D_800D1300 }", "{ 15, 1, D_800D1300 }", ".data differs at 800D1321"),
    ("func_8007AAE0", "D_800E2934 = 0;", "D_800E2934 = 1;", ".data differs at 800E2937"),
    ("func_800C5930", "2160,  9830", "2161,  9830", ".data differs at 800E9B1F"),
    ("func_800C6F84", "32767, 32764,", "32767, 32763,", ".data differs at 800E9CA3"),
    ("func_800C4C60", "int D_800E9B04 = 0;", "int D_800E9B04 = 1;", ".data differs at 800E9B07"),
    ("func_80013F84", "D_800D4A68, D_800EA204", "D_800D4A68, D_800EA208", ".data differs at 800D3F1F"),
    ("func_80013F84", "D_800D4B44, D_800EA208", "D_800D4B44, D_800EA204", ".data differs at 800D3F2F"),
    ("func_80013F84", "D_800EA45C, D_800EA480", "D_800EA45C, D_800EA45C", ".data differs at 800D3FC3"),
    ("func_80013F84",
     "D_800D3FC4[OPTION_BYTE_COUNT] = { 1, 1, 0, 0 }",
     "D_800D3FC4[OPTION_BYTE_COUNT] = { 1, 0, 0, 0 }",
     ".data differs at 800D3FC5"),
    ("func_80013F84", "D_800D4018 = 0;", "D_800D4018 = 1;", ".data differs at 800D4018"),
    ("func_80013F84", "int D_800D401C = 0;", "", "private definition D_800D4020 at 800D401C"),
    ("func_80013F84", "D_800D401C = 0;", "D_800D401C = 1;", ".data differs at 800D401F"),
    ("func_800147C4", "D_800D4020 = 0;", "D_800D4020 = 1;", ".data differs at 800D4020"),
    ("func_80013F84", '"New Player 1"', '"New Player 0"', "literal differs at 800EA4A3"),
    ("func_800147C4", '"Villains are%s sleepy"', '"Villains are%s asleep"', "literal differs at 800EA4E7"),
    ("func_8000D8F8", "{ 188, 134,  94 }", "{ 188, 134,  95 }", ".data differs at 800D3E46"),
    ("func_8000D8F8", "D_800D3E74 = &D_800D33D0", "D_800D3E74 = &D_800D3908", ".data differs at 800D3E76"),
    ("func_8000D8F8", "unsigned char D_801130F0[4];", "", "unmapped definition D_801130F4 at 801130F0"),
    ("func_8000D8F8", "short D_801130FA;", "int D_801130FA;", "object outside .bss"),
    ("func_80021420", "D_800D43BC, D_800D4398", "D_800D4398, D_800D43BC", ".data differs at 800DDD0F"),
    ("func_80021420", "D_800D4C38, D_800D4B94", "D_800D4C38, D_800D4C38", ".data differs at 800DDDCA"),
    ("func_8005C4C0", "D_800DFA68 = CREDITS_EXIT_ALLOWED;",
     "D_800DFA68 = CREDITS_EXIT_LOCKED;", ".data differs at 800DFA6B"),
    ("func_800626B0", "D_800E17CC = 100000.0f", "D_800E17CC = 10000.0f", ".data differs at 800E17CC"),
    ("func_800359F0", "D_800D48E8, D_800D4918", "D_800D4918, D_800D48E8", ".data differs at 800DE15E"),
    ("func_800359F0", "OPT_LABEL_STRAFE, OPT_LABEL_STRAFE_ALT, OPTION_END",
     "OPT_LABEL_STRAFE, OPTION_END, OPT_LABEL_STRAFE_ALT", ".data differs at 800DE25F"),
    ("func_800359F0", "{ 90, 150 }", "{ 90, 145 }", ".data differs at 800DE27F"),
    ("func_800359F0", "{ 90, 90 }", "{ 90, OPTION_END }", ".data differs at 800DE26F"),
    ("func_800359F0", "D_800DE280 = MENU_PAGE_NONE", "D_800DE280 = MENU_PAGE_TITLE", ".data differs at 800DE280"),
    ("func_800359F0", "D_800DE138 = 0", "D_800DE138 = 1", ".data differs at 800DE139"),
    ("func_8001BD50", "int D_8018CFC0[FILE_COUNT];", "int D_8018CFC0[FILE_COUNT - 1];", ".bss size differs"),
    ("func_8001BD50", "D_8018CDC0[FILE_COUNT]", "D_8018CDC0[FILE_COUNT - 1]", "unmapped definition D_8018CFC0"),
    ("func_8001BD50", "8 - 10 * PICTURE_WIDTH", "8 - 8 * PICTURE_WIDTH", ".data differs at 800D5BA6"),
    ("func_8001BD50", "sizeof(D_800EAA80) - 1", "sizeof(D_800EAA80) - 2", ".data differs at 800D5B9D"),
    ("func_8001BD50", "LETTER('K')", "LETTER('J')", "literal differs at 800EAA8F"),
    ("func_8001BD50", "D_800EAA80, D_800EAA88", "D_800EAA88, D_800EAA80", ".data differs at 800D5B93"),
    ("func_8001BD50", "D_800D5BAC = 0", "D_800D5BAC = 1", ".data differs at 800D5BAF"),
    ("func_8001ACB0", "short D_800D5B78 = -1", "short D_800D5B78 = 1", ".data differs at 800D5B78"),
    ("func_800196B8", "D_800D5B8C = D_80116FA0;", "D_800D5B8C = D_80116FA0 + 1;", "invalid .bss initializer target"),
    ("decodeHuffmanLzss", "RUN32(field(0, 3))", "RUN32(field(1, 3))", ".data differs at 80001C04"),
    ("decodeHuffmanLzss", "EIGHT(field, RUN8, 4, 5)", "EIGHT(field, RUN8, 4, 6)", ".data differs at 80001D54"),
    ("decodeHuffmanLzss", "unsigned int *D_80001BF8 = 0;", "unsigned int *D_80001BF8 = (unsigned int *)1;", ".data differs at 80001BFB"),
    ("decodeHuffmanLzss", "unsigned int D_80001BDC = 0;", "unsigned int D_80001BDC = 1;", ".data differs at 80001BDF"),
    ("decodeHuffmanLzss", "unsigned int D_80001BE0 = 0;", "", "unmapped definition D_80001BE4 at 80001BE0"),
    ("func_800196A4", "D_8015E518[512];", "D_8015E518[511];", "unmapped definition D_80166518 at 801664D8"),
    ("func_800196A4", "D_8015E518[512];", "D_8015E518[513];", "unmapped definition D_80166518 at 80166558"),
    ("func_80019680", "unsigned char D_800D5B5C = 0;", "", "unmapped definition D_800D5B60 at 800D5B5C"),
    ("func_80019680", "short D_800D5B68 = 0;", "", "unmapped definition D_800D5B6C at 800D5B68"),
    ("func_80019680", "short D_800D5B7C = 0;", "", "unmapped definition D_800D5B80 at 800D5B7C"),
    ("func_800197D8", "unsigned char D_8013E378[48];", "", "unmapped definition D_8013E3A8 at 8013E378"),
    ("func_800197D8", "unsigned char D_8013E4D0[20];", "", "unmapped definition D_8013E4E4 at 8013E4D0"),
    ("func_8001C140", "int D_800D5C14 = 320;", "int D_800D5C14 = 240;", ".data differs at 800D5C16"),
    ("func_8001C140", "int D_800D5C18 = 240;", "", ".data differs at 800D5C1B"),
    ("func_8008C8D0", "Vec3 D_8018FA78[CABLE_POINTS + 1];", "extern Vec3 D_8018FA78[CABLE_POINTS + 1];", ".bss size differs"),
    # IDO orders BSS by the first definition. The three values of the fighter
    # update have to follow the statics of the HUD in the same file.
    # The static variables of the HUD start at FF78. A shorter gap moves every later one.
    ("func_80093A1C", "static float D_8018FF68[4];", "", "unmapped definition D_8018FF88 at 8018FF78"),
    ("func_80093A1C", "D_8018FF68[4];", "D_8018FF68[3];", "unmapped definition D_8018FF88 at 8018FF84"),
    ("func_80093A1C", "D_8018FF68[4];", "D_8018FF6C[4];", "private definition D_8018FF6C at 8018FF68"),
    ("func_8009CE44", "D_800E3024[] = { 120.0f, 200.0f", "D_800E3024[] = { 120.0f, 201.0f",
     ".data differs at 800E3029"),
    ("func_80093A1C", "#define COUNT_DOWN(time)", "float D_8018FF88;\n\n#define COUNT_DOWN(time)",
     "unmapped definition D_8018FF88 at 8018FF68"),
    ("func_8001C244", "D_800D5C08 = 320 * 240", "D_800D5C08 = 640 * 480", ".data differs at 800D5C09"),
    ("func_8001C244", "640, 480, 16, 1, 4", "640, 480, 32, 1, 4", ".data differs at 800D5BED"),
    ("func_8001A2F4", "D_80166518[64 +", "D_80166518[40 +", "unmapped definition D_8018BD58 at 8018BD40"),
    ("func_8001C2F0", "VideoMode D_8018D018;", "extern VideoMode D_8018D018;", ".bss size differs"),
    ("func_8001C548", "2.0f / 3.0f", "0.5f", ".data differs at 800D5C59"),
    ("func_8001C548", "{  1.0f, -2.0f,  1.0f, 0.0f },\n};", "{  1.0f, -1.0f,  1.0f, 0.0f },\n};",
     ".data differs at 800D5CD8"),
    ("func_800210EC", "short D_800DDCF4 = 30;", "short D_800DDCF4 = 20;", ".data differs at 800DDCF5"),
    ("func_800C12A0", "*D_800E9164 = &D_800E9100[1];", "*D_800E9164 = &D_800E9100[0];", ".data differs at 800E9167"),
    ("func_800C3140", "0x334F, 1280", "0x324F, 1280", ".data differs at 800E95D6"),
    ("func_800CA980", "VI_LOW(VI_NTSC_DEFAULT, 0x311E)", "VI_LOW(VI_PAL_DEFAULT, 0x311E)", ".data differs at 800E9E40"),
    ("func_800CB110", "D_80197D00[1]", "D_80197D00[2]", ".bss alignment differs"),
    ("func_80019120", "D_80116F10[20];", "D_80116F10[18];", "unmapped definition D_80116F60"),
    ("func_80019680", "D_8013E518[2][1024];", "D_8013E518[2][512];", "unmapped definition D_8015E518 at 8014E518"),
    ("func_800197D8", "OSMesg D_8013E490[16];", "OSMesg D_8013E490[15];", ".bss alignment differs"),
    ("func_800C4C20", "{ 0, -1 }", "{ 0, 0 }", ".data differs at 800E9AD4"),
    ("func_800C2100", "OSMesg D_80197C50[1]", "OSMesg D_80197C50[2]", "object outside .bss"),
    ("func_800CACE0", "*D_800E9E90 = &D_80197CC0;", "*D_800E9E90 = 0;", ".data differs at 800E9E90"),
    # These arrays can shrink without changing the rounded section length.
    ("func_800210EC", "D_8018D128[16]", "D_8018D128[15]", ".bss alignment differs in src/status_draw.c, found 0x8018D164+4"),
    ("func_8000AFAC", "D_80112DA8[CAMERA_COUNT]", "D_80112DA8[9]", ".bss alignment differs"),
    ("func_8000AFAC", "CameraMove D_80112D20;", "int D_80112D1C;\nCameraMove D_80112D20;",
     ".bss alignment differs"),
    # The frame array keeps its alignment, but the display still reads the missing word.
    ("func_800210EC", "int D_8018D0A4;", "", "external reference to local .bss D_8018D0A4"),
    ("func_800210EC", "short D_800DDCF8 = 0;", "short D_800DDCF8 = -1;", ".data differs at 800DDCF8"),
    ("func_8003DFF4", "D_8018D510[GLAD_WAYPOINT_COUNT]", "D_8018D510[GLAD_WAYPOINT_COUNT - 1]",
     "unmapped definition D_8018EB00 at 8018EA98"),
    ("func_8004F858", "Vec3 D_8018EB18;", "Vec3 D_8018EB18;\nint D_8018EB24;", ".bss alignment differs"),
    ("func_80070A40", "Vec3 D_8018F3B8;", "int D_8018F3B4;\nVec3 D_8018F3B8;", ".bss alignment differs"),
    ("func_800645C0", "short D_8018F340[LEVEL_GROUP_COUNT];",
     "short D_8018F340[LEVEL_GROUP_COUNT];\nint D_8018F34C;", ".bss alignment differs"),
    # This halfword is inside the copied level state.
    ("func_80011990", "D_80113100.difficulty = MEDIUM;",
     "{ extern short D_80113DFA; D_80113DFA = 2; }", "external reference to local .bss"),
    ("func_80027640", "D_800DDE58 = 255", "D_800DDE58 = 0", ".data differs at 800DDE59"),
    ("func_800C0950", "D_80195730[16]", "D_80195730[15]", "redeclaration of 'D_80195730'"),
    ("func_800C0950", "D_80195730[16];", "D_80195730[16], extraEvent;", "object outside .bss"),
    ("func_800BAE60", "sizeof(D_80194720)", "sizeof(D_80194720) - 4", ".data differs at 800E9076"),
    ("func_800BAE60", "unsigned char D_801945FC[4];", "", "unmapped definition D_80194600"),
    ("func_800BB648", "D_800E8F3C[4] = { 0, 0, 0, 0 }", "D_800E8F3C[4] = { 0, 0, 0, 1 }",
     ".data differs at 800E8F43"),
    ("func_800BB648", "short D_800E8F3C[4] = { 0, 0, 0, 0 };", "", "unmapped definition D_800E8F44"),
    ("func_80006898", "D_80195320, sizeof", "(unsigned char *)0x80195320, sizeof",
     "missing buffer relocation at 800D1208"),
    ("func_800BBDD8", "D_80194720, sizeof", "(unsigned char *)0x80194720, sizeof",
     "missing buffer relocation at 800E9070"),
    ("func_80006898", "sizeof(D_80195320)", "sizeof(D_80195320) - 4", ".data differs at 800D120E"),
    ("func_80006898", "D_80195320, sizeof", "D_80195320 + 4, sizeof",
     "invalid initializer symbol"),
    ("func_80006898", "2, TASK_DP_WAIT", "1, TASK_DP_WAIT", ".data differs at 800D11D3"),
    ("func_80006898", "D_800D0360, 0x1000", "D_800EFA40, 0x1000", ".data differs at 800D11E1"),
    ("func_80006898", "0x800,", "0x400,", ".data differs at 800D11EE"),
    ("func_80006268", "&D_800F0060;", "&D_800F0060 + 1;", "invalid .bss initializer"),
    ("func_80006268", "D_800D11C8 = 0", "D_800D11C8 = 1", ".data differs at 800D11CB"),
    ("func_80006C30", "D_800D1230 = 32000", "D_800D1230 = 31999", ".data differs at 800D1232"),
    ("func_80006268", "ALBankFile *D_800F00C8;", "", ".bss size differs"),
    ("func_80006898", "D_800F0510[DMA_REQUESTS]", "D_800F0510[DMA_REQUESTS - 1]", "unmapped definition"),
    ("func_80006898", "D_800F0140[DMA_BUFFERS]", "D_800F0140[DMA_BUFFERS + 1]", "unmapped definition D_800F0500"),
    ("func_80006898", "unsigned char D_800F00D0[8];", "unsigned char D_800F00D0[4];",
     ".bss alignment differs in src/sound_driver.c, found 0x800F00D4+4 0x80112294+4"),
    ("func_80006898", "ALHeap D_80112298;", "ALHeap D_80112298, extraHeap;",
     "unmapped definition extraHeap at 801122A8"),
    ("func_80006898", "D_801122A8[0x200];", "D_801122A8[0x1F8];",
     "unmapped definition D_801124A8 at 801124A0"),
    ("func_80011DB4", "ActorList D_80113F58;", "", "unmapped definition D_80113F80 at 80113F54"),
    ("func_80011DB4", "ActorList D_80114018;", "", "unmapped definition D_80114040 at 80114014"),
    ("func_80011DB4", "ActorList D_80114168;", "", "unmapped definition D_80114190 at 80114164"),
    ("func_8000547C", "func_8003E990, func_8003EB44", "func_8003EB44, func_8003E990",
     ".data differs at 800D1196"),
    ("func_80002208", "D_800D1184 = 1", "D_800D1184 = 0", ".data differs at 800D1187"),
    ("func_80002208", "MAX_CONTACT_POINTS 63", "MAX_CONTACT_POINTS 64", "object outside .bss"),
    ("func_800BE90C", "ALGlobals *D_800E90D0 = 0;", "ALGlobals *D_800E90D0 = (ALGlobals *)1;",
     ".data differs at 800E90D3"),
    ("func_800BEB10", "unsigned char D_800E90E0 = 0;", "unsigned char D_800E90E0 = 1;",
     ".data differs at 800E90E0"),
    ("func_800BC6D0", "SETUPS(indexedAlt)", "SETUPS(indexed)", ".data differs at 800E8ED2"),
    ("func_800BC6D0", "lists[0], lists[1]", "lists[1], lists[0]", ".data differs at 800E8E33"),
    ("func_800BC6D0", "mipmapAlpha[4][9]", "mipmapAlpha[4][10]", "object outside .data"),
    ("func_800BC6D0", "10, 100, 255, 255", "10, 101, 255, 255", ".data differs at 800E8AED"),
    ("func_800BB848", "{ 0, 100, -20 }", "{ 0, 100, 20 }", ".data differs at 800E8F22"),
    ("func_800BBBA8", "{ 0, 0, 120 } }", "{ 0, 0, 100 } }", ".data differs at 800E8F4F"),
    ("func_800BD740", "D_80194618[32];", "D_80194618[31];", ".bss size differs"),
    ("func_800BD740", "D_80194618[32];", "D_80194618[31];\nstatic int c[2];",
     "unreferenced private BSS c without an address"),
    ("func_800BD740", "D_80194618[32];", "D_80194618[33];", "object outside .bss"),
    ("func_800BBDD8", "D_801900E0, sizeof", "D_801900E0 + 1, sizeof", "invalid .bss initializer"),
    ("func_800BBDD8", "D_801904E0, &D_801944E0", "D_801904E0, D_801904E0", ".data differs"),
    ("func_800BBDD8", "D_80194720", "D_80195320", "invalid initializer target"),
    ("func_800BBDD8", "D_80194720, sizeof", "D_80194720 + 8, sizeof", "invalid initializer symbol"),
    ("func_800BBDD8", "EIGHTH (65536 / 8)", "EIGHTH (65536 / 4)", ".data differs at 800E9098"),
    ("func_800BBDD8", "GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_BILERP),\n",
     "GFX_OTHER_MODE_H(TEXTURE_FILTER, FILTER_POINT),\n", ".data differs at 800E8FFE"),
    ("func_800B9750", "D_80190090[16];", "D_80190090[8];", "unmapped definition D_801900A0 at 80190098"),
    ("func_800B9750", "D_800E7FA0 = &D_80190060;", "D_800E7FA0 = &D_80190060 + 1;", "invalid .bss initializer"),
    ("func_800B9750", "unsigned long long *D_800E7FA0 = &D_80190060;", "", "unmapped definition D_800E7FA8"),
    ("func_800B9750", "unsigned char D_800E7F9C = 0;", "", "unmapped definition D_800E7FA0 at 800E7F9C"),
    ("func_800BAD48", "unsigned int D_800E7FAC = 0;", "", "external reference to local .data D_800E7FAC"),
    ("func_800183E8", "D_800D404C[3] = { 2, 0, 1 }", "D_800D404C[3] = { 2, 1, 0 }", ".data differs at 800D404F"),
    ("func_800183E8", "D_800D404C[3] = { 2, 0, 1 }", "D_800D404C[2] = { 2, 0 }", ".data size differs"),
    ("cosFloat", "2.605780637968037e-06", "2.605780637968037e-05", "literal differs at 800EEE61"),
    ("func_80013424", "int D_800D3E80 = 1;", "int D_800D3E80 = 0;", ".data differs"),
    ("func_80013788", "OSMesg D_801145D8[SCHEDULER_QUEUE_SIZE];", "OSMesg D_801145D8[40];", "object outside .bss"),
    ("func_80013788", "OSMesg D_801145D8[SCHEDULER_QUEUE_SIZE];", "OSMesg D_801145D8[8];", ".bss size differs"),
    ("func_80013788", "D_801145D8", "D_801145DC", "unmapped definition D_801145DC"),
    ("func_800135D0", "func_800C08D0(D_80194610)",
     "func_800C08D0(((void **)&D_800D3E80)[197092])", "reference outside .data"),
    ("func_80025F98", "unsigned long long D_8018D168;", "unsigned long long D_8018D168;\nint D_8018D170;",
     "unmapped definition D_8018D170 at 8018D168"),
    ("func_80025F98", "unsigned long long D_8018D168;", "unsigned long long D_8018D168;\nint extraTimer;", "object outside .bss"),
    ("func_80025F98", "unsigned long long D_8018D168;", "unsigned int D_8018D168;", ".bss size differs"),
    ("func_80014124", "static int loaded = 0;", "static int loaded = 1;", ".data differs"),
    ("func_80013D1C", "12, 14, 16", "12, 14, 17", ".data differs at 800D3FF3"),
    ("func_80013F84", '"New Player 4"', '"New Player 5"', "literal differs at 800EA4D3"),
    ("func_80013F84", '"New Player 3"', '"New Player 3" + 1', ".data differs at 800D400F"),
    ("func_80013C88", '"New Player 1"', '"New Player 1" + 128', ".data differs at 800D4006"),
    ("func_80013C88", '"New Player 1"', '"New Player 1" + 1536', "pointer outside"),
    ("func_800BFA60", "w->flags = BANK_PATCHED;", "w->flags = 2;", "unverified inline caller"),
    ("func_800BFA60", "func_800BFA60(s->wavetable, offset, table);", "", "unreferenced static"),
    ("func_800BFB5C", "bank->flags = BANK_PATCHED;", "bank->flags = 3;", "unverified inline caller"),
    ("vec2Normalize", "#include \"angles.h\"", "#include \"angles.h\"\nint D_80114A20[64];", "unmapped definition"),
    ("func_800197D8", "D_007BD4E0", "D_007BD4E4", "unmapped symbol D_007BD4E4"),
    ("func_800BB670", "D_800CEF30_graphicsStart", "D_800CEF30_unknown", "unmapped symbol D_800CEF30_unknown"),
    ("func_80036FFC", '"              "', '"             ."', "literal differs at 800EB991"),
    ("func_8003B95C", "static int D_800DE318 = 0;", "static int D_800DE318 = 1;", ".data differs at 800DE31B"),
]

FIXTURES = [
    ("static_callback.c", "func_800C55D0", "func_800C7B00 defined outside its indexed unit"),
    ("indexed_literal.c", "vec2Normalize", "literal differs at 800EA1B4"),
    ("local_literal.c", "vec2Normalize", "unmapped definition"),
    ("data_call.c", "vec2Length", "unmapped call"),
    ("dead_static.c", "bootHook", "unreferenced static"),
    ("static_pointer.c", "bootHook", "unreferenced static"),
    ("unused_holder.c", "func_800BFA60", "unreferenced static"),
    ("broken_caller.c", "bootHook", "unverified static"),
    ("extern_literal.c", "vec2Normalize", "external reference to local literal"),
    ("offset_literal.c", "vec2Normalize", "external reference to local literal"),
    ("offset_literal.c", "vec3Normalize", "external reference to local literal"),
]


def mapping_errors(items, memory):
    row = dict(file="src/geometry.c", section=".rodata", vram="0x800EA1B0", size="8")
    prefix = dict(row, section=".strings", vram="0x800EA498", size="64")
    table = dict(id="func_800BF3DC", bound="0x800BF454", load="0x800BF46C", vram="0x800EEE08", words="9")
    loader = dict(file=items["func_80000DA0"].file, section=".data", vram="0x80001BD0", size="564")
    mapping([loader, row], [table], items, memory)
    cases = [
        ([dict(loader, vram="0x80001260")], [], "invalid mapped range"),
        ([dict(loader, vram="0x80001E00")], [], "invalid mapped range"),
        ([dict(loader, file="src/geometry.c")], [], "invalid mapped range"),
        ([row, row], [], "duplicate"),
        ([row, dict(row, file="src/level_state.c", vram="0x800EA1B4")], [], "overlapping"),
        ([dict(row, section=".dta")], [], "unknown"),
        ([prefix], [], "string prefix"),
        ([dict(prefix, size="63"), row], [], "string prefix"),
        ([dict(row, size="-4")], [], "invalid mapped range"),
        ([dict(row, vram="0x12")], [], "invalid mapped range"),
        ([], [dict(table, words="8")], "invalid switch bound"),
        ([dict(row, file="src/audio/dispatch.c")], [table], "switch outside"),
    ]
    for rows, tables, diagnostic in cases:
        try:
            mapping(rows, tables, items, memory)
        except ValueError as error:
            if diagnostic in str(error):
                continue
            raise
        raise ValueError(f"accepted invalid section map: {diagnostic}")
    base = dict(file="src/camera.c", section=".bss", vram="0x80112D00", size="992")
    gaps = dict(base, padding="0x80112D12+2 0x80112D1C+4")
    mapping([base], [], items, memory, [gaps])
    bad_gaps = [[gaps, gaps], [dict(gaps, padding="0x80112D1C+0")],
                [dict(gaps, padding="0x80112D12+3 0x80112D14+2")],
                [dict(gaps, padding="0x801130DC+4")]]
    for bad in bad_gaps:
        try:
            mapping([base], [], items, memory, bad)
        except ValueError as error:
            if "invalid alignment" in str(error):
                continue
            raise
        raise ValueError("accepted invalid alignment")
    task = dict(file="src/sound_driver.c", section=".data", vram="0x800D11D0", size="64")
    storage = dict(file="src/yield_buffers.c", section=".bss", vram="0x80195320", size="1024")
    pair = dict(file=task["file"], field="0x800D1208", storage=storage["file"])
    mapping([task, storage], [], items, memory, buffers=[pair])
    bad_buffers = [
        ([pair, pair], storage), ([dict(pair, field="0x800D120C")], storage),
        ([dict(pair, field="0x800D1206")], storage), ([pair], dict(storage, size="1020")),
        ([dict(pair, storage=task["file"])], dict(storage, file="src/render_frame.c")),
        ([pair], dict(storage, size="1028")),
        ([pair], dict(storage, vram="0x8019531C", size="1028")),
    ]
    for bad, target in bad_buffers:
        try:
            mapping([task, target], [], items, memory, buffers=bad)
        except ValueError as error:
            if "invalid buffer" in str(error):
                continue
            raise
        raise ValueError("accepted invalid buffer reference")
    sample = dict(symbol="D_007BD4E0", hi="0x80019908", lo="0x80019918")
    changes = [[dict(sample, symbol="D_007CD4E0")], [dict(sample, lo="0x8001991C")],
               [dict(sample, hi="0x800198E8")], [sample, sample],
               [dict(sample, symbol="D_007CD4E0_badEnd")], [dict(sample, symbol="func_007BD4E0")],
               [dict(symbol="D_0002010C", hi="0x80006040", lo="0x80080ABC")],
               [sample, dict(sample, symbol="D_007BD4E0_other")]]
    indexed = dict(symbol="D_800E9AF0", hi="0x800C4F28", lo="0x800C4F30", form="addu/lw")
    load = dict(symbol="D_80000308", hi="0x800C9A0C", lo="0x800C9A10", form="lw")
    changes.extend([[dict(indexed, form="lw")], [dict(load, form="addu/lw")],
                    [dict(load, form="addiu")], [dict(sample, form="or")]])
    clobbered = bytearray(memory)
    struct.pack_into(">I", clobbered, 0x8001990C - BOOT, 0x240A0001)  # li t2,1
    struct.pack_into(">I", clobbered, 0x800C4F2C - BOOT, 0x002A0823)  # subu at,at,t2
    changes.extend([[sample], [indexed]])
    for changed in changes:
        try:
            linker_addresses(changed, clobbered if changed in ([sample], [indexed]) else memory, items)
        except ValueError as error:
            if "invalid linker address" in str(error):
                continue
            raise
        raise ValueError(f"accepted invalid linker address: {changed}")
    return len(cases) + len(changes) + len(bad_gaps) + len(bad_buffers)


def fixture(file, folder):
    """The C files beside the tests use addresses, like the quotes in the tests."""
    copy = Path(folder, file)
    copy.write_text(named((ROOT / "tests" / file).read_text()), newline="\n")
    return copy


def local_callback(by_name, source, sections, memory):
    """Verify both procedures with a test inventory that puts them in one file.

    The real inventory puts the callback in a different file. FIXTURES
    verifies that the same source is then rejected as a stale local copy.
    """
    from dataclasses import replace
    from check import compare, compiler

    caller = by_name["func_800C55D0"]
    unit = [caller, replace(by_name["func_800C7B00"], file=caller.file)]
    symbols = {name: item.address for name, item in by_name.items()}
    return compare(unit, source, compiler(), symbols, sections, memory, unit)


def normalize_fixture(by_name, names, source, sections, memory):
    """Check a small file whose constants begin with those of the normalize functions.

    In geometry.c they follow 112 bytes of other constants. Code, addresses
    and constants are compared with PAL as in every other check.
    """
    from copy import copy
    from check import compare, compiler

    group = [by_name[name] for name in names]
    unit = [item for name, item in by_name.items() if name == item.id and item.file == group[0].file]
    symbols = {name: item.address for name, item in by_name.items()}
    own = copy(sections)
    own[group[0].file, ".rodata"] = 0x800EA1B0, 8
    return compare(group, source, compiler(), symbols, own, memory, unit)


def local_function_as_data(source):
    """A local text definition cannot supply a pointer variable in the ROM."""
    pointer = named("D_80001BC8")
    before, decl, after = source.partition(f"extern unsigned char *{pointer};")
    if not decl or pointer in before or pointer not in after:
        raise ValueError("stale output pointer control")
    return f"{before}void {pointer}(void) {{}}{after.replace(pointer, f'(*(unsigned char **){pointer})')}"


def unused_helper(source):
    """Keep the useful helper under a different name. Ignore the indexed helper's result."""
    alternate = source.replace(named("func_800BFA60"), "patchWaveTable")
    alternate = alternate.replace(named("static void func_800BFA68"),
                                  named("static int func_800BFA60(int a) { return a * 5 + 3; }\n"
                                        "static void func_800BFA68"))
    return alternate.replace("    for (i = 0; i < f->seqCount;",
                             named("    func_800BFA60(offset);\n    for (i = 0; i < f->seqCount;"))


def nested_headers(check, item):
    """Keep the draft's private headers local to its own include chain."""
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        draft = Path(folder, Path(item.file).name)
        draft.write_bytes((ROOT / item.file).read_bytes())
        # render.h includes math/fixed.h, which needs src/matrix.h. This
        # unrelated file beside the draft must not override that lookup.
        (draft.parent / "matrix.h").write_text("#error unrelated draft header\n", newline="\n")
        return check([item], draft)


def locked_runtime(check, item, source):
    """Reproduce a transient Windows lock after the compiler has exited."""
    from unittest.mock import patch
    clean = tempfile.TemporaryDirectory.cleanup
    attempts = []

    def locked_once(directory):
        attempts.append(directory)
        if len(attempts) == 1:
            raise PermissionError("MSYS runtime is still in use")
        clean(directory)

    try:
        with patch.object(tempfile.TemporaryDirectory, "cleanup", locked_once):
            result, = check([item], source)
        if len(attempts) != 2 or attempts[0] is not attempts[1] or Path(attempts[0].name).exists():
            raise ValueError("the compiler directory was not released after a transient lock")
        return result
    finally:
        if attempts:
            clean(attempts[0])


def check_stack_report(check):
    # addiu sp,sp,-32, then lw ra,28(sp). Never waive either difference.
    memory = struct.pack(">II", 0x27BDFFE0, 0x8FBF001C)
    item = check.Item("frame", BOOT, 8, "synth.c", "frame")
    frame = struct.pack(">I", 0x27BDFFD0)
    result = check.Result(item, frame + struct.pack(">I", 0x8FBF002C), differences=(0, 4))
    if result.passed or not check.failure_detail(result, memory)[1]:
        raise ValueError("the report lost a pair of stack differences")
    result.error = "also a bad literal"
    if check.failure_detail(result, memory)[1]:
        raise ValueError("the report hid a section error")
    # Changed register, base, branch, missing word.
    for word in (0x8FB0002C, 0x8F9F002C, 0x17A00002, None):
        body = frame if word is None else frame + struct.pack(">I", word)
        result = check.Result(item, body, differences=(0, 4))
        detail, only_offsets = check.failure_detail(result, memory)
        if only_offsets or "first other +0x4" not in detail:
            raise ValueError(f"lost an instruction difference in {detail}")
    for instr in (0x17A00002, 0xBFA00002, 0xCFA00002, 0x8F9F0002):
        if check.stack_offset(struct.pack(">I", instr), struct.pack(">I", instr + 4), 0):
            raise ValueError(f"wrong stack classification for 0x{instr:08X}")

    # A byte at sp + index + displacement. Two shifts separate the addu
    # from the store. A dynamic index must never imply a fixed stack slot.
    def indexed(offset, prefix=0, add=0x03B16821, middle=0x0005C400, store=0xA1A00000):
        return struct.pack(">6I", prefix, 0, add, middle, 0x00047C03, store | offset)

    item = check.Item("indexed", BOOT, 24, "indexed.c", "indexed")
    result = check.Result(item, indexed(0x60), differences=(20,))
    detail, only_offsets = check.failure_detail(result, indexed(0x260))
    if result.passed or not only_offsets or "indexed" not in detail:
        raise ValueError(f"missed the indexed string terminator in {detail}")
    fixed = struct.pack(">I", 0xA3A00260)
    if check.first_slot_split(indexed(0x260) + fixed, indexed(0x60) + fixed):
        raise ValueError("an indexed store was treated as a fixed slot")
    # Non-stack addition, overwrite the address, cross a call, branch
    # directly to the store or enter via a jump table.
    for fields in (dict(add=0x02116821), dict(middle=0x00056C00),
                   dict(middle=0x0C000400), dict(prefix=0x11000004),
                   dict(prefix=0x03200008), dict(prefix=0x08000105)):
        result = check.Result(item, indexed(0x60, **fields), differences=(20,))
        if check.failure_detail(result, indexed(0x260, **fields))[1]:
            raise ValueError(f"unsupported indexed stack inference for {fields}")
    for fields, changes in ((dict(add=0x03B26821), (8, 20)), (dict(store=0xA5A00000), (20,))):
        result = check.Result(item, indexed(0x60, **fields), differences=changes)
        if check.failure_detail(result, indexed(0x260))[1]:
            raise ValueError("missed a different index register or store width")

    # Two vector components used again, with their second loads reversed.
    # One unchanged access can be the only evidence for a crossed pair.
    def loads(a, b, c, d):
        return struct.pack(">IIII", 0xC7A40000 | a, 0xC7A60000 | b, 0xC7A80000 | c, 0xC7AA0000 | d)

    original = loads(0xA4, 0x9C, 0xA4, 0x9C)
    moved = loads(0x64, 0x5C, 0x64, 0x5C)
    swapped = loads(0x64, 0x5C, 0x5C, 0x64)
    item = check.Item("loads", BOOT, 16, "loads.c", "loads")
    result = check.Result(item, swapped, differences=(0, 4, 8, 12))
    detail, only_offsets = check.failure_detail(result, original)
    if result.passed or not only_offsets or "same PAL offset at +0x0 and +0x8" not in detail:
        raise ValueError(f"missed exchanged stack operands in {detail}")
    split = loads(0xA4, 0x9C, 0x30, 0x9C)
    if check.first_slot_split(original, split) != ("PAL", 0, 8):
        raise ValueError("missed a split with an unchanged load")
    if check.first_slot_split(split, original) != ("compiled", 0, 8):
        raise ValueError("missed a merge of two offsets")
    # The positive stack adjustment happens to equal a load offset.
    leave = struct.pack(">I", 0x27BD00A4)
    for left, right in ((original, moved), (original, swapped[:-4]),
                        (original + leave, moved + leave)):
        if check.first_slot_split(left, right) is not None:
            raise ValueError("reported an unsupported stack split")


def mutation_drafts(items):
    """Catch obsolete source edits before the first control build."""
    by_name = {name: v for v in items.values() for name in (v.id, v.symbol)}
    drafts = []
    sources = {}
    for cases in (CASES, STORAGE):
        for name, old, new, diagnostic in cases:
            item = by_name[name]
            old = named(old)
            if "obsolete reference" not in diagnostic:
                new = named(new)
            if item.file not in sources:
                sources[item.file] = (ROOT / item.file).read_text()
            text = sources[item.file]
            if cases is CASES:
                # A prototype or call can precede the definition.
                signature = r"(?m)^[A-Za-z_][^;{}()\n]*\b(" + item.symbol + r")\([^;{}]*\)\s*\{"
                definition, = re.finditer(signature, text)
                start = definition.start(1)
                end = text.index("\n}", start)
                if text[start:end].count(old) != 1:
                    raise ValueError(f"stale control for {name}: {old}")
                altered = text[:start] + text[start:end].replace(old, new) + text[end:]
            else:
                # Storage renames must also change all uses in the same file, but no longer name that contains this one.
                altered = re.sub(r"(?<!\w)" + re.escape(old) + r"(?!\w)", lambda _: new, text)
            if altered == text:
                raise ValueError(f"unchanged draft for {name}: {old}")
            drafts.append((item, altered, diagnostic, f"{name}: {old} -> {new}"))
    return drafts


def check_mutations(check, drafts):
    """Compile each independent edit once, reporting failures in input order."""
    def attempt(task):
        number, (item, text, diagnostic, label) = task
        path = Path(folder, f"control{number}.c")
        path.write_text(text, newline="\n")
        result, = check([item], path)
        expected = addressed(diagnostic) in addressed(result.error) if diagnostic else bool(result.differences)
        if result.passed or not expected:
            return f"Unexpected result for {label}: {result.error or 'accepted'}"

    print(f"Checking {len(drafts)} altered source files with two IDO workers", flush=True)
    missed = 0
    with tempfile.TemporaryDirectory(dir=BUILD) as folder, ThreadPoolExecutor(max_workers=2) as pool:
        for error in pool.map(attempt, enumerate(drafts)):
            if error:
                print(error)
                missed += 1
    return missed


def run(items, check, sections, memory, model_check, link_errors, assembled, drafts):
    by_name = {name: v for v in items.values() for name in (v.id, v.symbol)}
    originals = defaultdict(list)
    examples = (saves.CLOCK | weapons.ROUTINES | actioncalls.ROUTINES | boxcalls.ROUTINES |
                channelcalls.ROUTINES | clockcalls.ROUTINES | displaycalls.ROUTINES |
                voicegraph.ROUTINES | widefloatcalls.ROUTINES |
                dmacalls.ROUTINES | contacts.ROUTINES | taskcalls.ROUTINES |
                framecalls.ROUTINES | framequeue.ROUTINES |
                bootchain.ROUTINES |
                glyphcalls.ROUTINES | raypair.ROUTINES |
                gunturns.ROUTINES | sightboard.ROUTINES | probecalls.ROUTINES | shotedges.ROUTINES |
                camerafixed.ROUTINES | closecamera.ROUTINES |
                gladview.ROUTINES | bossarms.ROUTINES | bossentry.ROUTINES | towbend.ROUTINES |
                lightcalls.ROUTINES | listcalls.ROUTINES | matrixcalls.ROUTINES | splinecalls.ROUTINES |
                vicalls.ROUTINES | radarcalls.ROUTINES | cablecalls.ROUTINES | snapcalls.ROUTINES |
                nodecalls.ROUTINES | stepcalls.ROUTINES | pakcalls.ROUTINES | wholecalls.ROUTINES |
                placecalls.ROUTINES | platformcalls.ROUTINES | racecalls.ROUTINES | ringcalls.ROUTINES | coldpad.ROUTINES |
                routecalls.ROUTINES | scene_detail.ROUTINES | surfacecalls.ROUTINES | optioncalls.ROUTINES |
                pausecalls.ROUTINES | levelpi.ROUTINES | pushcalls.ROUTINES | fxcalls.ROUTINES |
                overlaycalls.ROUTINES | tiefirecalls.ROUTINES | keylayouts.ROUTINES |
                {os_calls.REGISTER, 0x8005C4C0, 0x800626B0})
    for item in items.values():
        if (item.file in saves.UNITS or item.address in examples
                or item.file in {"src/geometry.c", "src/os/queue.c",
                          "src/os/vi_swap_buffer.c", "src/audio/heap.c", "src/audio/globals.c", "src/scheduler.c",
                          "src/math/sine.c", "src/math/cosine.c", "src/os/pi_manager.c", "src/os/timer.c",
                          "src/audio/bank.c", "src/audio/player_allocate.c", "src/os/crc.c", "src/os/pak_scan.c", "src/os/pak_status.c",
                          "src/os/debug_io.c", "src/audio/dispatch.c", "src/resource_load.c",
                          "src/save_and_input.c", "src/os/message_receive.c",
                          "src/actor_update.c", "src/render_frame.c", "src/frame_time.c",
                          "src/menu.c", "src/menu_picture.c",
                          "src/os/si_access.c", "src/os/pi_access.c", "src/os/controller.c", "src/music.c",
                          "src/sound_play.c", "src/sound_task.c"}
                or item.address < MAIN or item.symbol == "sqrtf" or item.id == "func_80017B50"):
            originals[item.file].append(item)
    good = [r for file, group in originals.items() for r in check(group, ROOT / file)]
    static_items = ("vec2Scale", "vec2Length", "vec2Normalize")
    static_file = ROOT / "tests/static_call.c"
    local = normalize_fixture(by_name, static_items, static_file, sections, memory)
    local.extend(normalize_fixture(by_name, static_items[1:], ROOT / "tests/header_call.c",
                                   sections, memory))
    literals_file = ROOT / "tests/named_literal.c"
    literals = normalize_fixture(by_name, ("vec2Normalize", "vec3Normalize"), literals_file, sections, memory)
    local.extend(nested_headers(check, by_name["func_800BBB48"]))
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        callback = fixture("static_callback.c", folder)
        local.extend(local_callback(by_name, callback, sections, memory))
        counter = by_name["func_800CACE0"]
        draft = Path(folder, "timer.c")
        text = (ROOT / counter.file).read_text()
        # The header declares this variable for other files. Give its declaration a different name.
        for old, new in (('#include "timer.h"', '#define D_80197CE0 shared\n#include "timer.h"\n#undef D_80197CE0'),
                         ("unsigned long long D_80197CE0;", "static unsigned long long D_80197CE0;")):
            old, new = named(old), named(new)
            if text.count(old) != 1:
                raise ValueError(f"stale private variable in {counter.file}")
            text = text.replace(old, new)
        draft.write_text(text, newline="\n")
        local.extend(check([counter], draft))
        # A long declaration list makes CFE spill preprocessed input to disk.
        # Windows IDO needs a writable MSYS root for this path.
        large = Path(folder, "geometry.c")
        declarations = "".join(f"extern int long_input_{i}(void);\n" for i in range(1200))
        large.write_text(declarations + (ROOT / "src/geometry.c").read_text(), newline="\n")
        local.extend(check([by_name["vec2Length"]], large))
        if os.name == "nt":
            # Git Bash finds mingw64/bin/git.exe, PowerShell normally finds cmd/git.exe.
            from unittest.mock import patch
            from check import compiler, compare
            _, env = compiler()
            git_root = Path(env["PATH"].split(os.pathsep, 1)[0]).parent.parent
            with patch("shutil.which", return_value=str(git_root / "mingw64/bin/git.exe")):
                bash = compiler()
            symbols = {name: item.address for name, item in by_name.items()}
            local.extend(compare([by_name["vec2Length"]], large, bash, symbols, sections, memory))
            local.append(locked_runtime(check, by_name["vec2Length"], large))
    bad = [r for r in good + local + literals if not r.passed]
    for r in bad:
        print("Rejected positive control", r.item.symbol, r.error or r.differences[:3])
    if bad:
        return 1
    mixed_errors = mixed_pool()
    mixed_errors += startup.placement(good)
    mixed_errors += linked.layout()
    extra, addresses = relocation_controls()
    addresses += wide_loads(by_name, sections, memory)
    extra += inline_controls(check, by_name)
    accepted, inline_errors = inline_units(check, by_name, sections, memory)
    extra += accepted
    inline_errors += inline_rejections(check, by_name)
    print(f"{len(good) + len(assembled) + len(local) + len(literals) + 2 + extra} positive controls accepted")
    exercise(good, sections)
    exercise_controller(good)
    coldpad.exercise(good, sections)
    pakcalls.exercise(good, sections)
    exercise_resources(good, memory)
    boot_inputs = good + assembled
    levelpi.exercise(boot_inputs, sections)
    pushcalls.exercise(good, sections)
    fxcalls.exercise(good, sections)
    overlaycalls.exercise(good, sections)
    tiefirecalls.exercise(good, sections)
    keylayouts.exercise(good, sections)
    wholecalls.exercise(good, sections)
    optioncalls.exercise(good, sections)
    pausecalls.exercise(good, sections)
    glyphcalls.exercise(good, sections)
    raypair.exercise(good, sections)
    linked.arithmetic(good, sections)
    conversion_errors = widefloatcalls.exercise(good, sections)
    voicegraph.exercise(good, sections)
    saves.exercise(good, sections)
    weapons.exercise(good, sections)
    scene_detail.exercise(good, sections)
    routecalls.exercise(good, sections)
    actioncalls.exercise(good, sections)
    racecalls.exercise(good, sections)
    channelcalls.exercise(good, sections)
    clockcalls.exercise(good, sections)
    displaycalls.exercise(good, sections)
    dmacalls.exercise(good, sections)
    contacts.exercise(good, sections)
    taskcalls.exercise(good, sections)
    boxcalls.exercise(good, sections)
    placecalls.exercise(good, sections)
    framecalls.exercise(good, sections)
    lightcalls.exercise(good, sections)
    gunturns.exercise(good, sections)
    sightboard.exercise(good, sections)
    probecalls.exercise(good, sections)
    shotedges.exercise(good, sections)
    closecamera.exercise(good, sections)
    camerafixed.exercise(good, sections)
    gladview.exercise(good, sections)
    bossarms.exercise(good, sections)
    bossentry.exercise(good, sections)
    towbend.exercise(good, sections)
    listcalls.exercise(good, sections)
    platformcalls.exercise(good, sections)
    width_errors = actor_sizes.check_layouts(items)
    width_errors += audio_sizes.check_layouts()
    matrixcalls.exercise(good, sections)
    splinecalls.exercise(good, sections)
    radarcalls.exercise(good, sections)
    cablecalls.exercise(good, sections)
    vicalls.exercise(good, sections)
    os_mistakes, mask_table = processor.controls(items, model_check, memory)
    os_mistakes += contexts.controls(items, model_check, memory, mask_table)
    start = firstboot.exercise(boot_inputs, sections, items, memory, mask_table)
    mainpad.exercise(boot_inputs, sections, items, memory)
    prefirst.exercise(boot_inputs, sections, items, memory, mask_table)
    levelfirst.exercise(boot_inputs, sections, items, memory)
    levelsupply.exercise(boot_inputs, sections, items, memory)
    os_mistakes += bootchain.controls(boot_inputs, sections, items, memory, model_check, check, start)
    framequeue.exercise(good, sections)
    snapcalls.exercise(good, sections)
    nodecalls.exercise(good, sections)
    ringcalls.exercise(good, sections)
    surfacecalls.exercise(good, sections)
    stepcalls.exercise(good, sections)
    os_mistakes += os_calls.controls(items, check, memory)
    os_mistakes += os_calls.registration_controls(good, items, check, sections, memory)
    missed = check_mutations(check, drafts)
    with tempfile.TemporaryDirectory(dir=BUILD) as folder:
        for file, name, diagnostic in FIXTURES:
            source = fixture(file, folder)
            if file == "indexed_literal.c":
                result, = normalize_fixture(by_name, (name,), source, sections, memory)
            else:
                result, = check([by_name[name]], source)
            if result.passed or addressed(diagnostic) not in addressed(result.error):
                print(f"Unexpected result for {file}: {result.error or 'accepted'}")
                missed += 1
        item = by_name["decodeHuffmanLzss"]
        draft = Path(folder, "boot_main.c")
        draft.write_text(local_function_as_data((ROOT / item.file).read_text()), newline="\n")
        result, = check([item], draft)
        if "unmapped definition D_80001BC8" not in result.error:
            print("Local function used as output pointer:", result.error or "accepted")
            missed += 1
        draft = Path(folder, "local.c")
        bank = by_name["func_800BFA60"]
        draft.write_text(unused_helper((ROOT / bank.file).read_text()), newline="\n")
        result, = check([bank], draft)
        if "no inline effect" not in result.error:
            print("Ignored inline result:", result.error or "accepted")
            missed += 1
        # A constant expression can disappear along with the entire guard.
        # Merely removing its body changes the caller, even though no
        # instruction in the matching result depends on the argument.
        guards = ((1, ""), (1, " == 1"), (57, " == 57"), (57, " < 58"))
        for value, comparison in guards:
            text = unused_helper((ROOT / bank.file).read_text())
            text = text.replace("return a * 5 + 3;", f"int y = a * 3; return y - a * 3 + {value};")
            draft.write_text(text.replace(named("func_800BFA60(offset);"),
                             named(f"if (func_800BFA60(offset){comparison})")), newline="\n")
            result, = check([bank], draft)
            if "no inline effect" not in result.error:
                print("Constant inline guard:", value, comparison, result.error or "accepted")
                missed += 1
        handler = by_name["func_800BF3DC"]
        switch = (ROOT / handler.file).read_text()
        cases = "case AUDIO_EVENT_PITCH:", "case AUDIO_EVENT_FX_MIX:"
        if any(switch.count(case) != 1 for case in cases):
            raise ValueError(f"stale switch control in {handler.file}")
        first, between, second = re.split("|".join(cases), switch)
        draft.write_text(first + cases[1] + between + cases[0] + second, newline="\n")
        result, = check([handler], draft)
        if "switch target at 800EEE18 differs" not in result.error or result.differences:
            print("Swapped switch cases:", result.error or "accepted")
            missed += 1
        draft.write_text(literals_file.read_text().replace("threshold2", "D_80012340"), newline="\n")
        result, = normalize_fixture(by_name, ("vec2Normalize",), draft, sections, memory)
        if "unmapped definition D_80012340" not in result.error:
            print("Wrong constant address:", result.error or "accepted")
            missed += 1
        draft.write_text(static_file.read_text().replace("vec2Length", "unknownLength"), newline="\n")
        result, = normalize_fixture(by_name, ("vec2Normalize",), draft, sections, memory)
        if "local jump outside" not in result.error:
            print("Unknown local callee:", result.error or "accepted")
            missed += 1
        draft.write_text(literals_file.read_text().replace("0.0001f", "0.0002f"), newline="\n")
        result, = normalize_fixture(by_name, ("vec3Normalize",), draft, sections, memory)
        if "literal differs at 800EA1B4" not in result.error:
            print("Wrong named constant:", result.error or "accepted")
            missed += 1
        source = fixture("static_callback.c", folder)
        draft.write_text(source.read_text().replace(named("func_800C7B00"), "unknownCallback"), newline="\n")
        result, = check([by_name["func_800C55D0"]], draft)
        if "unmapped local procedure" not in result.error:
            print("Unknown callback:", result.error or "accepted")
            missed += 1
    total = (len(CASES) + len(STORAGE) + len(FIXTURES) + 7 + len(guards) + mapping_errors(items, memory)
             + mixed_errors + addresses + os_mistakes + inline_errors + width_errors + link_errors + conversion_errors)
    print(f"{total - missed}/{total} planted mistakes detected for the expected reason")
    return int(bool(missed))
