"""Localize private symbols in the Linux PDFium SDK without moving any ELF sections."""

from pathlib import Path
from struct import Struct, pack_into, unpack_from
import sys

# ELF64 little-endian, as shipped for Linux x86-64 and AArch64.
SECTION = Struct("<IIQQQQIIQQ")
SYMBOL = Struct("<IBBHQQ")
SHT_RELA, SHT_DYNSYM = 4, 11
SHT_GNU_HASH, SHT_GNU_VERSYM = 0x6FFFFFF6, 0x6FFFFFFF
PUBLIC = (b"FPDF", b"FORM_", b"FSDK_")


def rebuild_hash(data, offset, size, names, symbols, private):
    # The original globals are grouped by GNU hash bucket. A stable partition
    # keeps that order, so we can rebuild the index in the original space.
    count, first, words, shift = unpack_from("<4I", data, offset)
    if (not count or not words or first > min(private)
            or size != 16 + 8 * words + 4 * (count + len(symbols) - first)):
        raise ValueError("Unexpected PDFium GNU hash layout")
    first += len(private)
    bloom = [0] * words
    buckets = [0] * count
    chains = []
    previous = None
    for i in range(first, len(symbols)):
        start = names + symbols[i][0]
        h = 5381
        for byte in data[start:data.index(0, start)]:
            h = (33 * h + byte) & 0xffffffff
        bloom[(h // 64) % words] |= (1 << (h % 64)) | (1 << ((h >> shift) % 64))
        bucket = h % count
        if not buckets[bucket]:
            buckets[bucket] = i
        elif bucket != previous:
            raise ValueError("Unexpected PDFium GNU hash ordering")
        else:
            chains[-1] &= ~1  # Only the final symbol of each bucket has bit 0 set.
        chains.append(h | 1)
        previous = bucket
    layout = Struct(f"<4I{words}Q{count}I{len(chains)}I")
    layout.pack_into(data, offset, count, first, words, shift, *bloom, *buckets, *chains)
    data[offset + layout.size:offset + size] = bytes(size - layout.size)
    return layout.size


def isolate(data):
    if data[:6] != b"\x7fELF\x02\x01" or unpack_from("<H", data, 16)[0] != 3:
        raise ValueError("Expected an ELF64 little-endian PDFium shared library")
    table, = unpack_from("<Q", data, 40)  # e_shoff
    stride, count = unpack_from("<HH", data, 58)  # e_shentsize, e_shnum
    if stride != SECTION.size or not count or table + count * stride > len(data):
        raise ValueError("Missing or invalid PDFium ELF section headers")
    sections = [SECTION.unpack_from(data, table + i * stride) for i in range(count)]
    dyn, = [i for i, section in enumerate(sections) if section[1] == SHT_DYNSYM]
    offset, size, strings, first, _, entry = sections[dyn][4:]
    if entry != SYMBOL.size or not first or offset + size > len(data):
        raise ValueError("Invalid PDFium dynamic symbol table")
    names = sections[strings][4]
    symbols = list(SYMBOL.iter_unpack(data[offset:offset + size]))
    private = set()
    for i, (name, info, visibility, section, value, length) in enumerate(symbols):
        if i >= first and section and not data.startswith(PUBLIC, names + name):
            private.add(i)
            symbols[i] = (name, info & 0x0f, visibility, section, value, length)  # STB_LOCAL
    if not private:
        return

    # Local symbols must precede every global in .dynsym. Preserve the relative
    # order of the rest, including imports and all public PDFium entry points.
    order = sorted(range(len(symbols)), key=lambda i: i >= first and i not in private)
    indices = {old: new for new, old in enumerate(order)}
    symbols = [symbols[i] for i in order]
    for i, symbol in enumerate(symbols):
        SYMBOL.pack_into(data, offset + i * entry, *symbol)
    pack_into("<I", data, table + dyn * stride + 44, first + len(private))  # sh_info
    for index, (_, kind, _, _, start, length, link, _, _, step) in enumerate(sections):
        if link != dyn:
            continue
        if kind == SHT_RELA and step == 24 and length % step == 0:
            # The high half of Elf64_Rela.r_info is the symbol index.
            for pos in range(start + 12, start + length, step):
                old, = unpack_from("<I", data, pos)
                pack_into("<I", data, pos, indices[old])
        elif kind == SHT_GNU_VERSYM and length == 2 * len(order):
            versions = unpack_from(f"<{len(order)}H", data, start)
            for i, old in enumerate(order):
                pack_into("<H", data, start + 2 * i, 0 if old in private else versions[old])
        elif kind == SHT_GNU_HASH:
            used = rebuild_hash(data, start, length, names, symbols, private)
            pack_into("<Q", data, table + index * stride + 32, used)  # sh_size
        else:
            raise ValueError(f"Unsupported PDFium symbol reference section {kind:#x}")


if __name__ == "__main__":
    source, output = map(Path, sys.argv[1:])
    contents = bytearray(source.read_bytes())
    isolate(contents)
    output.write_bytes(contents)
