import struct, sys
X = (0x3F08A79B, 0xE25CC287, 0x93D27AB9, 0x20DEA7BF)
def read(path):
    b = open(path, 'rb').read()
    magic, size = struct.unpack_from('<HI', b, 0)
    blocks = [[struct.unpack_from('<I', b, 6 + 16*k + 4*i)[0] ^ X[i] for i in range(4)] for k in range(3)]
    return b[:6], blocks
def write(header, blocks):
    out = bytearray(header)
    for blk in blocks:
        for i, v in enumerate(blk):
            out += struct.pack('<I', v ^ X[i])
    return bytes(out)
def partner(path):
    header, (mod, key, xr) = read(path)
    inv = [pow(k, -1, m) for k, m in zip(key, mod)]
    return write(header, [mod, inv, xr])
if __name__ == '__main__':
    src, dst = sys.argv[1], sys.argv[2]
    open(dst, 'wb').write(partner(src))
