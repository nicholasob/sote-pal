"""Whole-stream reads through the linked flag and adaptive Huffman decoders."""
import struct

from linked import CallBuffers, guarded_calls
from resources import RAM, examples, packed_flags
from lzh import LIMIT, ROOT, SYMBOLS, Tree, compress, distance_prefixes

READ = 0x8001B2E8
ROUTINES = {READ, 0x8001B1B4, 0x80000630, 0x80000844, 0x80000C24, 0x80000DA0}


def adaptive_stream():
    # Keep one frequent symbol to bound execution time. Place distinct runs in
    # the history for matches from each prefix class just after the rebuild.
    tokens = list(range(32, 56))
    for value, count in enumerate((4, 3, 2, 5, 6), 33):
        tokens.extend([value] * count)
    tokens.extend([65, 66, 67, (2, 11), (0, 5)])
    tokens += [90] * (LIMIT - SYMBOLS - len(tokens))
    markers = (60, 300, 860, 1940, 3480)
    for n, back in enumerate(markers):
        tokens[-back:12 - back] = range(128 + n * 16, 140 + n * 16)
    tail = [34, 33, 34, 35, 36, 37, 127, 128, 254, 90, 33]
    tokens.extend(tail + [(2, 9), (0, 6)])
    since_rebuild = len(tail) + 9 + 6
    for back in markers:
        tokens.append((back + since_rebuild - 1, 12))
        since_rebuild += 12
    tokens += [35, 36, 0, 255, (1, 8)]

    tree = Tree()
    prefixes = list(distance_prefixes())
    bits, output = [], bytearray()
    for token in tokens:
        if isinstance(token, int):
            bits.append(tree.encode(token))
            output.append(token)
        else:
            distance, length = token
            bits += [tree.encode(253 + length), prefixes[distance >> 6], f"{distance & 63:06b}"]
            for _ in range(length):
                output.append(output[-1 - distance])
    stream = "".join(bits)
    stream += "0" * (-len(stream) % 8)
    payload = struct.pack(">I", len(output)) + int(stream, 2).to_bytes(len(stream) // 8, "big")
    return payload + bytes(2), bytes(output), tree.weight[ROOT]


def exercise(results, sections):
    vm, call, verify, visited = guarded_calls(results, sections, ROUTINES, "whole stream",
                                              6_000_000, [(0x80001BD0, 564)], timeout_us=10_000_000)
    verify(0x80001BD0, bytes(52))
    buf = CallBuffers(vm)
    payload, expected, final_weight = adaptive_stream()
    # The input doubles as the high boundary of the decoder workspace.
    work = buf.alloc(0x225C + len(payload), fill=0xCE)
    source = work + 0x225C
    vm.mem_write(source - RAM, payload)
    out = buf.alloc(len(expected) + 16, fill=0xAA)
    buf.store(0x8018BD5C, "iI", 0, source)
    buf.store(0x8013E4E6, "h", 1)
    call(READ, 0, -1, out, 1)
    verify(out, b"\xAA" * len(expected))

    buf.store(0x8018BD5C, "i", 1)
    buf.store(0x8013E4E6, "h", 0)
    for tokens, decoded in examples():
        packed = packed_flags(tokens)
        src = buf.alloc(len(packed))
        vm.mem_write(src - RAM, packed)
        buf.store(0x8018BD60, "I", src)
        vm.mem_write(out - RAM, b"\xAA" * (len(decoded) + 16))
        call(READ, 0, -1, out, 1, writable=[(out, len(decoded))])
        verify(out, decoded + b"\xAA" * 16)

    # A zero length returns after setting the cursor and workspace pointers.
    pointers = [(0x80001BC8, 8), (0x80001BE4, 32)]
    buf.store(0x8013E4E6, "h", -1)
    buf.store(0x8018BD60, "I", buf.alloc(8))
    call(READ, 0, -1, out, 1, writable=pointers)
    buf.store(0x8013E4E6, "h", 1)
    buf.store(0x8018BD60, "I", source)
    vm.mem_write(out - RAM, b"\xAA" * (len(expected) + 16))
    call(READ, 0, -1, out, 1, writable=pointers + [
        (0x80001BD4, 5), (work, 0x2254), (out, len(expected))])
    verify(out, expected + b"\xAA" * 16)
    verify(work + 4 * ROOT, struct.pack(">I", final_weight))
    # Exercise the new encoder against the compiled decoder too. The history
    # expires, wraps and sees overlapping copies well beyond a single window.
    raw = bytes(range(241)) * 18 + b"ab" * 60 + b"!"
    packet = compress(raw) + bytes(2)
    if len(packet) > len(payload) or len(raw) > len(expected):
        raise ValueError("encoded example does not fit its guarded buffers")
    vm.mem_write(source - RAM, packet)
    buf.store(0x8018BD60, "I", source)
    vm.mem_write(out - RAM, b"\xAA" * (len(raw) + 16))
    call(READ, 0, -1, out, 1, writable=pointers + [
        (0x80001BD4, 5), (work, 0x2254), (out, len(raw))])
    verify(out, raw + b"\xAA" * 16)
    buf.check_guards(verify)
    if visited != ROUTINES:
        raise ValueError(f"unvisited stream routines {ROUTINES - visited}")
    print("MIPS whole-stream reads passed, including window wrap and a Huffman tree rebuild")
