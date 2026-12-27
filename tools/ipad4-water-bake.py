"""Bake the DJ spray in ribbon coordinates, using the local Xbox sprite."""
import argparse
import math
from pathlib import Path
import random
import struct

W, H, FRAMES = 64, 512, 32


def sprite(data):
    # Xbox 32x32 indexed texture, sixteen BGRA entries, Morton-order texels.
    if len(data) != 1120 or struct.unpack_from('<6I',data) != (2,8,32,32,19,0) or max(data[96:])>15:
        raise ValueError('unsupported apm_spray_01 texture')
    bits = [sum(((v>>i)&1)<<(2*i) for i in range(5)) for v in range(32)]
    return [data[35+4*data[96+x+2*y]]/255 for y in bits for x in bits]


def bake_frame(tex, frame):
    # Repeat the emission sequence every second. Drops born before time
    # zero continue across the loop boundary. The runtime curve supplies
    # gravity, direction and local width, so only lateral drift is baked.
    rng = random.Random(731)
    pixels = [0.]*(W*H)
    for i in range(300):
        lateral = rng.gauss(0, .24)
        drift = rng.gauss(0, .33)
        radius = rng.uniform(2, 6)
        opacity = rng.uniform(.25,.85)
        if i%5==0:
            radius *= 2.3
            opacity *= .44
        for cycle in (0,1):
            t = ((frame/FRAMES-i/300)%1+cycle)/2
            x = W*(.5+.5*(lateral+drift*t+.12*math.sin(13*t-4*math.pi*frame/FRAMES)))
            y = H*t
            rx, ry = radius*(1+.6*t), radius*(1.4+t)
            for py in range(max(0,int(y-ry)), min(H,math.ceil(y+ry))):
                sy = int(16+16*(py+.5-y)/ry)
                if not 0<=sy<32:
                    continue
                for px in range(max(0,int(x-rx)), min(W,math.ceil(x+rx))):
                    sx = int(16+16*(px+.5-x)/rx)
                    if 0<=sx<32:
                        pixels[py*W+px] += opacity*tex[sy*32+sx]
    # Straight alpha with a soft lateral edge.
    return bytes(round(148*(1-math.exp(-v))*min(1,x/8,(W-1-x)/8))
                 for i,v in enumerate(pixels) for x in (i%W,))


def bake(tex):
    atlas = bytearray(1024*1024)
    for frame in range(FRAMES):
        tile = bake_frame(tex,frame)
        for y in range(H):
            start = (frame//16*H+y)*1024+frame%16*W
            atlas[start:start+W] = tile[y*W:(y+1)*W]
    # GLES 2 GL_ALPHA samples black RGB. Supply the original spray palette's
    # grey range separately so the material still controls lighting and tint.
    result = bytearray(len(atlas)*2)
    result[0::2] = bytes(122 + a*62//148 for a in atlas)
    result[1::2] = atlas
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('output',type=Path)
    args = parser.parse_args()
    atlas = bake(sprite(args.source.read_bytes()))
    with args.output.open('w') as f:
        for i in range(0,len(atlas),128):
            f.write('"'+''.join('\\x%02x'%x for x in atlas[i:i+128])+'"\n')
