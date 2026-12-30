"""The NLZW unpacker of Pinball Illusions' resource library (docs/illusions.md), from the pMAX stub's own routine (0x378a to 0x38c6
of the unscrambled stub, with the arithmetic coder at 0x34ed, 0x3475 and 0x3552).

An LZW over a dictionary of 256 one-byte strings (a node: parent, byte, length), whose codes are written with an arithmetic coder
(32-bit low, high and code; the range scaled by the number of codes there can be). Every code is as likely as any other, so a code
is just the scaled count. The first code of a block is a plain byte; a code equal to the dictionary's size is the string that
repeats its own first byte; the dictionary is made again when it has 7,999 strings.
"""
M = 0xffffffff
TOP = 0x80000000
MAXDICT = 0x1f3f


def clz32(x):
    return 32 - x.bit_length()


class Bits:
    """The stream's bits, in 16-bit words that are big end first (the stub reads them so)."""

    def __init__(self, data):
        self.data = data
        self.at = 0  # in bits

    def get(self, count):
        value = 0
        for _ in range(count):
            byte = self.data[self.at >> 3] if (self.at >> 3) < len(self.data) else 0
            value = (value << 1) | ((byte >> (7 - (self.at & 7))) & 1)
            self.at += 1
        return value


def unpack(data, size):
    bits = Bits(data)
    out = bytearray()
    low, high, code, pending = 0, M, bits.get(32), 0

    def count(total):
        return ((code - low + 1) * total - 1) // (high - low + 1)

    def narrow(symbol, total):
        nonlocal low, high
        rng = high - low + 1
        new_high = (low + (symbol + 1) * rng // total - 1) & M
        low = (low + symbol * rng // total) & M
        high = new_high

    def shift(k, flip):
        nonlocal low, high, code
        code = ((code << k) | bits.get(k)) & M
        high = ((high << k) | ((1 << k) - 1)) & M
        low = (low << k) & M
        if flip:
            code ^= TOP
            high ^= TOP
            low ^= TOP

    def renormalise():
        nonlocal pending
        while True:
            lead = clz32(low ^ high)
            if lead == 0:  # the top bits differ: as many bits as the two are close to a half (low 01.., high 10..) are taken off
                k = min(clz32((~low & M) << 1 & M), clz32((high << 1) & M))
                if k:
                    pending += k
                    shift(k, True)
                return
            if pending:
                shift(1, False)
                pending = 0
                continue
            shift(lead, False)
            return

    def new_dictionary():
        return [(0xffff, i, 1) for i in range(256)]

    nodes = new_dictionary()
    total = 256
    while len(out) < size:
        # the first code after the dictionary is made: a byte
        c = count(total)
        narrow(c, total)
        renormalise()
        total += 1
        out.append(c & 0xff)
        prev = c
        while True:
            c = count(total)
            narrow(c, total)
            renormalise()
            total += 1
            if c == len(nodes):  # the string that repeats its own first byte
                string = expand(nodes, prev)
                string.append(string[0])
            else:
                string = expand(nodes, c)
            out += string
            nodes.append((prev, string[0], nodes[prev][2] + 1))
            if len(out) >= size:
                return bytes(out[:size])
            prev = c
            if len(nodes) >= MAXDICT:
                break
        nodes = new_dictionary()
        total = 256
    return bytes(out[:size])


def expand(nodes, code):
    string = bytearray()
    while code != 0xffff:
        parent, byte, _ = nodes[code]
        string.append(byte)
        code = parent
    string.reverse()
    return string
