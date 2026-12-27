"""Bake looping NewFlat animations from local indexed Xbox particle sprites."""
import argparse
import math
from pathlib import Path
import struct
import zlib

# Each 32-pixel row contains 16 frames. Keep the source colours for additive fire.
SOURCES = (
    ('dt_flametest01', 'fire', 24),
    ('apm_flame_01', 'fire', 24),
    ('apm_flamequad_01', 'fire', 24),
    ('HI_cp_smoke', 'smoke', 9),
    ('BA_APM_smokePuff01s', 'smoke', 10),
    ('dt_nj_puff01b', 'dust', 14),
    ('apm_fallingwater_01', 'water', 24),
    ('apm_spray_01', 'mist', 12),
)
SIZE = 32
FRAMES = 16


def decode(data):
    version, depth, width, height, fmt, _, _, palette = struct.unpack_from('<8I', data)
    if ((version,depth)!=(2,8) or width not in (8,16,32,64,128)
            or height not in (8,16,32,64,128)):
        raise ValueError('unsupported particle dimensions')
    if fmt == 0 and not palette and len(data)==32+4*width*height:
        colours = [(r,g,b,a) for b,g,r,a in struct.iter_unpack('4B',data[32:])]
        ids = range(width*height)
    elif fmt == 19 and palette in (64,1024) and len(data)==32+palette+width*height:
        colours = [(r,g,b,a) for b,g,r,a in struct.iter_unpack('4B',data[32:32+palette])]
        ids = data[32+palette:]
        if max(ids) >= len(colours):
            raise ValueError('invalid palette index')
    else:
        raise ValueError('unsupported particle image')
    # Xbox Morton order interleaves bits only while both axes have bits left.
    def offsets(size, axis):
        other = height if axis == 0 else width
        bits = [i+min(i+axis,other.bit_length()-1) for i in range(size.bit_length()-1)]
        return [sum(((v>>i)&1)<<bit for i,bit in enumerate(bits)) for v in range(size)]
    return [[colours[ids[x+y]] for x in offsets(width,0)] for y in offsets(height,1)]


def flow(kind, x, y, phase):
    # Periodic displacement in sprite coordinates. Particle world motion,
    # tint and lifetime remain controlled by the original script.
    s, c = math.sin, math.cos
    if kind == 'fire':
        x += (.035+.10*(1-y))*s(phase+8*y) + .035*s(2*phase+16*y+5*x)
        y += .055*c(phase+7*x+3*y)
    elif kind == 'water':
        x += .04*s(15*y-2*phase+4*x)
        y += .11*s(8*y-phase+3*x) + .035*c(12*x-2*phase)
    else:
        radius = math.hypot(x-.5,y-.5)
        strength = {'smoke':.28,'dust':.19,'mist':.13}[kind]
        angle = strength*s(phase+radius*8)
        u,v = x-.5,y-.5
        x = .5 + u*c(angle)-v*s(angle) + .025*s(phase*2+9*y)
        y = .5 + u*s(angle)+v*c(angle) + .035*c(phase+8*x)
    return x,y


def frame(sprite, kind, index):
    phase = math.tau*(index%FRAMES)/FRAMES
    last = len(sprite)-1
    result = bytearray()
    for j in range(SIZE):
        for i in range(SIZE):
            x,y = flow(kind,i/(SIZE-1),j/(SIZE-1),phase)
            x,y = [max(0,min(last,v*last)) for v in (x,y)]
            a,b = min(last-1,int(x)), min(last-1,int(y))
            dx,dy = x-a,y-b
            for channel,(tl,tr,bl,br) in enumerate(zip(sprite[b][a],sprite[b][a+1],sprite[b+1][a],sprite[b+1][a+1])):
                sample = (tl*(1-dx)+tr*dx)*(1-dy)+(bl*(1-dx)+br*dx)*dy
                if channel==3:
                    sample *= min(1,i/2,j/2,(SIZE-1-i)/2,(SIZE-1-j)/2)
                result.append(round(sample))
    return result


def plume(index):
    """Composite 24 rising hot spots into one additive flame layer."""
    heat = [0.] * (SIZE*SIZE)
    for k in range(24):
        t = (index % FRAMES / FRAMES + k / 24) % 1
        x = 15.5 + (1-t)*7*math.sin(13.71*k) + 3*math.sin(8*t+2.3*k)
        y = 23 - 19*t
        radius = 7 - 4*t
        for j in range(SIZE):
            for i in range(SIZE):
                r2 = ((i-x)/radius)**2 + ((j-y)/(1.45*radius))**2
                heat[j*SIZE+i] += max(0,1-r2)**2 * (1-t)*min(1,t*12)
    pixels = bytearray()
    for i,h in enumerate(heat):
        x,y = i%SIZE,i//SIZE
        a = min(1,h*.68) * min(1,x/3,y/3,(31-x)/3,(31-y)/3)
        pixels.extend((255, min(255,round(56+68*h)), min(255,round(12*h*h)),round(255*a)))
    return pixels


def cloud(index, steam):
    """Loop several drifting puffs in one tile, fading each at both ends."""
    density = [0.] * (SIZE*SIZE)
    for k in range(12):
        t = (index % FRAMES / FRAMES + k / 12) % 1
        x = 15.5 + (4 if steam else 7)*math.sin(k*17+2*t)
        y = 23-15*t + 3*math.sin(11*k)
        radius = (5 if steam else 7) + 5*t
        weight = math.sin(math.pi*t)**2
        for j in range(SIZE):
            for i in range(SIZE):
                r2 = ((i-x)**2+(j-y)**2)/radius**2
                density[j*SIZE+i] += weight*max(0,1-r2)**2
    pixels = bytearray()
    for i,d in enumerate(density):
        x,y = i%SIZE,i//SIZE
        a = (1-math.exp(-d))*min(1,x/4,y/4,(31-x)/4,(31-y)/4)
        pixels.extend((255,255,255,round(255*a)))
    return pixels


# Eight tiles per clip. The first is a single sprite for isolated members
# of a mixed batch. The remaining seven form a seamless four-sprite loop.
def group_tile(sprite, frame):
    tile = bytearray()
    h,w = len(sprite),len(sprite[0])
    centres = [(8,8,16)] if frame is None else []
    if frame is not None:
        phase = math.tau*(frame%7)/7
        for k in range(4):
            x = 4.8 + (k%2)*6.4 + .75*math.sin(phase+2*k)
            y = 4.8 + (k//2)*6.4 + .75*math.cos(phase+3*k)
            centres.append((x,y,8))
    for j in range(16):
        for i in range(16):
            r=g=b=a=0.
            for x,y,size in centres:
                u,v = (i+.5-x)/size+.5,(j+.5-y)/size+.5
                if not (0<=u<1 and 0<=v<1):
                    continue
                sr,sg,sb,sa = sprite[int(v*h)][int(u*w)]
                remain = 1-sa/255
                r,g,b,a = sr*sa+r*remain,sg*sa+g*remain,sb*sa+b*remain,sa+a*remain
            tile.extend((round(r/a),round(g/a),round(b/a),round(a)) if a else (0,0,0,0))
    return tile


def bake_groups(files, f):
    clips = []
    for filename,path in sorted(files.items()):
        try:
            sprite = decode(path.read_bytes())
        except ValueError as exc:
            print(f'Using original texture for {filename}: {exc}')
            continue
        key = zlib.crc32(filename[:-len('.img.xbx')].encode())^0xffffffff
        clips.append((key,sprite))
    height = max(1,(len(clips)+7)//8)*16
    if height > 2048:
        raise ValueError('particle atlas exceeds GLES texture limit')
    f.write(f'static constexpr unsigned groupHeight = {height};\n')
    f.write('static const char groupPixels[] =\n')
    for start in range(0,height//16*8,8):
        tiles = [group_tile(sprite,frame) for _,sprite in clips[start:start+8]
                 for frame in (None,*range(7))]
        for y in range(16):
            line = b''.join(tile[y*64:y*64+64] for tile in tiles).ljust(4096,b'\0')
            f.write('"'+''.join('\\x%02x'%v for v in line)+'"\n')
    f.write(';\nstatic constexpr uint32_t groupKeys[]{')
    f.write(''.join(f'0x{key:08x}u,' for key,_ in clips)+'0};\n')


def bake(directory, output, inventory=None):
    import ipad4_plumes as plumes
    files = {f.name.lower():f for f in directory.glob('*.img.xbx')}
    with output.open('w') as f:
        f.write('static const char effectPixels[] =\n')
        rows = []
        for row,(name,kind,speed) in enumerate(SOURCES):
            path = files.get(name.lower()+'.img.xbx')
            if path:
                sprite = decode(path.read_bytes())
                tiles = [frame(sprite,kind,i) for i in range(FRAMES)]
                rows.append((zlib.crc32(name.lower().encode())^0xffffffff,row,speed))
                for y in range(SIZE):
                    for tile in tiles:
                        line = tile[128*y:128*(y+1)]
                        f.write('"'+''.join('\\x%02x'%v for v in line)+'"\n')
            else:
                f.write('"'+r'\0'*(SIZE*SIZE*FRAMES*4)+'"\n')
        for generate in (plume, lambda i: cloud(i,False), lambda i: cloud(i,True)):
            tiles = [generate(i) for i in range(FRAMES)]
            for y in range(SIZE):
                for tile in tiles:
                    line = tile[128*y:128*(y+1)]
                    f.write('"'+''.join('\\x%02x'%v for v in line)+'"\n')
        plume_rows = {}
        for row,(name,kind) in enumerate(plumes.SOURCES.items(),11):
            path = files.get(name+'.img.xbx')
            if not path:
                f.write('"'+r'\0'*(SIZE*SIZE*FRAMES*4)+'"\n')
                continue
            sprite = decode(path.read_bytes())
            tiles = [plumes.tile(sprite,kind,i) for i in range(FRAMES)]
            plume_rows[name]=(row,plumes.SPEED[kind],12 if kind=='spray' else 6 if kind=='fire' else 8)
            for y in range(SIZE):
                for tile in tiles:
                    line = tile[128*y:128*(y+1)]
                    f.write('"'+''.join('\\x%02x'%v for v in line)+'"\n')
        f.write(';\nstatic constexpr EffectClip effectClips[]{\n    {},\n')
        for checksum,row,speed in rows:
            f.write(f'    {{0x{checksum:08x}u, {row}, {speed}}},\n')
        f.write('};\n')
        f.write('static constexpr PlumeRule plumeRules[]{\n')
        for (label,texture),(name,jet) in sorted(plumes.rules(inventory).items() if inventory else []):
            if name in plume_rows:
                row,fps,layers=plume_rows[name]
                f.write(f'    {{0x{label:08x}u, {{0x{texture:08x}u,{row},{fps}}}, {layers}, {int(jet)}}},\n')
        f.write('    {0xffffffffu, {}, 0}\n};\n')
        bake_groups(files,f)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('--inventory',type=Path)
    args = parser.parse_args()
    bake(args.directory,args.output,args.inventory)
