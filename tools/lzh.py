"""Adaptive Huffman and sliding-window compression for the PAL main program."""
from bisect import bisect_right

SYMBOLS = 314
ROOT = 2 * SYMBOLS - 2
LIMIT = 0x8000


class Tree:
    """Encode with weight-ordered sibling pairs. Negative entries are leaves."""

    def __init__(self):
        self.rebuild([(1, ~symbol) for symbol in range(SYMBOLS)])

    def rebuild(self, leaves):
        # Merge the two lightest remaining nodes. Keep older nodes first on ties.
        self.weight, self.child = map(list, zip(*leaves))
        for left in range(0, ROOT, 2):
            weight = self.weight[left] + self.weight[left + 1]
            pos = bisect_right(self.weight, weight)
            self.weight.insert(pos, weight)
            self.child.insert(pos, left)
        self.index = {child: pos for pos, child in enumerate(self.child)}

    def encode(self, symbol):
        node = self.index[~symbol]
        path = ""
        while node != ROOT:
            path = str(node % 2) + path
            node = self.index[node & ~1]

        if self.weight[ROOT] == LIMIT:
            self.rebuild([((w + 1) // 2, c) for w, c in zip(self.weight, self.child) if c < 0])
        node = self.index[~symbol]
        while node != ROOT:
            # Move the subtree to the end of its old weight class.
            last = bisect_right(self.weight, self.weight[node]) - 1
            a, b = self.child[node], self.child[last]
            self.child[node], self.child[last] = b, a
            self.index[a], self.index[b] = last, node
            self.weight[last] += 1
            node = self.index[last & ~1]
        self.weight[ROOT] += 1
        return path


def distance_prefixes():
    """Canonical code for the upper six bits of each distance."""
    prefix = 0
    for width, count in enumerate((1, 3, 8, 12, 24, 16), 3):
        for _ in range(count):
            yield f"{prefix:0{width}b}"
            prefix += 1
        prefix <<= 1


# The decoder permits lengths 3..60 and distances up to 4036 bytes
# before the cursor. Keep one search tree per hash of the first three
# bytes. The parent of a root is a dummy node in the second half.
WINDOW = 4096
MAX_LENGTH = 60
HISTORY = WINDOW - MAX_LENGTH
EMPTY = -1


class History:
    """Sliding lexicographic index for the PAL main compressor."""

    def __init__(self):
        self.parent = [EMPTY] * WINDOW
        self.left = [EMPTY] * WINDOW
        self.right = [EMPTY] * (2 * WINDOW)
        self.key = [b""] * WINDOW

    def expire(self, node):
        parent = self.parent[node]
        if parent == EMPTY:  # superseded by an identical string
            return
        left, right = self.left, self.right
        a, b = left[node], right[node]
        if a == EMPTY or b == EMPTY:
            replacement = b if a == EMPTY else a
        else:
            # Replace by the predecessor, lifting its left subtree.
            replacement = a
            while right[replacement] != EMPTY:
                replacement = right[replacement]
            if replacement != a:
                old_parent = self.parent[replacement]
                child = left[replacement]
                right[old_parent] = child
                if child != EMPTY:
                    self.parent[child] = old_parent
                left[replacement] = a
                self.parent[a] = replacement
            right[replacement] = b
            self.parent[b] = replacement
        branch = right if right[parent] == node else left
        branch[parent] = replacement
        if replacement != EMPTY:
            self.parent[replacement] = parent
        self.parent[node] = EMPTY

    def add(self, pos, key, search):
        """Return the longest prefix on the insertion path, then the closest."""
        if pos > HISTORY:
            self.expire((pos - HISTORY - 1) % WINDOW)
        node = pos % WINDOW
        self.key[node] = key
        self.left[node] = self.right[node] = EMPTY

        # guess: XOR the nibbles of the next two bytes. A tree keyed
        # only by the first byte first chooses differently at +0x11F9.
        pair = key[1] ^ key[2]
        bucket = key[0] + (((pair ^ (pair >> 4)) & 15) << 8)
        parent = WINDOW + bucket
        branch = self.right
        length, distance = 1, HISTORY
        while branch[parent] != EMPTY:
            old = branch[parent]
            previous = self.key[old]
            if search and previous[:3] == key[:3]:
                n = 3
                while n < len(key) and previous[n] == key[n]:
                    n += 1
                back = (node - old) % WINDOW
                if n > length or (n == length and back < distance):
                    length, distance = n, back
            if previous == key:
                a, b = self.left[old], self.right[old]
                self.left[node], self.right[node] = a, b
                if a != EMPTY:
                    self.parent[a] = node
                if b != EMPTY:
                    self.parent[b] = node
                self.parent[old] = EMPTY
                break
            parent = old
            branch = self.right if key > previous else self.left
        branch[parent] = node
        self.parent[node] = parent
        return length, distance


def tokens(data):
    """Emit literal or length symbols and zero-based match distances."""
    history = History()
    cursor = 0
    for pos in range(len(data) - 2):
        length, back = history.add(pos, data[pos:pos + MAX_LENGTH], pos == cursor)
        if pos == cursor:
            if length == 1:
                yield data[pos], None
            else:
                yield length + 253, back - 1
            cursor += length
    for value in data[cursor:]:
        yield value, None


def compact_tokens(data):
    """For mods, prefer the nearest tie and wait one byte for a longer match."""
    # Each chain contains positions with the same three-byte prefix. The
    # oldest valid position is still in the ring when we search it.
    recent = {}
    previous = [-1] * WINDOW

    def remember(i):
        old = i - HISTORY
        if old >= 0:
            key = data[old:old + 3]
            if recent.get(key) == old:
                del recent[key]
        key = data[i:i + 3]
        previous[i % WINDOW] = recent.get(key, -1)
        recent[key] = i

    def match(i):
        limit = min(MAX_LENGTH, len(data) - i)
        best, distance = 1, None
        if limit < 3:
            return best, distance
        j = recent.get(data[i:i + 3], -1)
        first = max(0, i - HISTORY)
        while j >= first:
            if data[j + best] == data[i + best]:
                n = 3
                while n < limit and data[j + n] == data[i + n]:
                    n += 1
                if n > best:
                    best, distance = n, i - j - 1
                    if n == limit:
                        break
            j = previous[j % WINDOW]
        return best, distance

    i = 0
    while i < len(data):
        length, distance = match(i)
        remember(i)
        if length == 1 or (length < MAX_LENGTH and match(i + 1)[0] > length):
            yield data[i], None
            i += 1
        else:
            yield length + 253, distance
            for j in range(i + 1, i + length):
                remember(j)
            i += length


def compress(data, *, compact=False):
    """Pack a big-endian size and an MSB-first stream, ending on a byte."""
    tree = Tree()
    prefixes = list(distance_prefixes())
    bits = []
    output = bytearray(len(data).to_bytes(4, "big"))
    stream = compact_tokens(data) if compact else tokens(data)
    for symbol, distance in stream:
        bits.append(tree.encode(symbol))
        if distance is not None:
            bits.extend((prefixes[distance >> 6], f"{distance & 63:06b}"))
        if len(bits) >= 4096:
            chunk = "".join(bits)
            limit = len(chunk) & ~7
            output.extend(int(chunk[:limit], 2).to_bytes(limit // 8, "big"))
            bits = [chunk[limit:]]
    last = "".join(bits)
    if last:
        last += "0" * (-len(last) % 8)
        output.extend(int(last, 2).to_bytes(len(last) // 8, "big"))
    return bytes(output)


def main_block(data):
    """Write onto the input buffer and round the stored length to 16 bytes."""
    payload = compress(data)
    end = (len(payload) + 15) & ~15
    if end > len(data):
        raise ValueError("the compressed main block does not fit the input buffer")
    # guess: an in-place compressor left the bytes up to the next
    # multiple of 16 unchanged. They come from the rebuilt main image.
    return payload + data[len(payload):end]
