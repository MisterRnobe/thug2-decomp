"""Generate offline review material without writing to the installation."""
import argparse
from html import escape
import json
from pathlib import Path
import re
import struct
import wave
import zlib

def load(path):
    return json.loads(path.read_text(encoding="utf-8"))

def checksum(name):
    value = zlib.crc32(name.replace("/", "\\").lower().encode("ascii")) ^ 0xffffffff
    return f"{value:08x}"

def save(path, obj):
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")

def duration(header):
    if header[:3] != b"BIK":
        raise ValueError("not a Bink stream")
    frames, rate, scale = struct.unpack_from("<I16xII",header,8)
    return round(frames*scale/rate,3)

def subs(out, en, ru):
    buf=(out/"subtitles.qb").read_bytes()
    by_text={v:k for k,v in en.items() if k.startswith("cutscene_subtitles.")}
    groups={}
    for m in re.finditer(rb'\x2b(....)([a-zA-Z0-9_]+)_Subtitles\x00',buf,re.S):
        pos=buf.find(b'\x16'+m[1]+b'\x07')
        if pos>=0:
            groups[pos]=m[2].decode("ascii")
    def scalar(pos,key):
        if buf[pos:pos+7]!=bytes.fromhex(key):
            raise ValueError(f"unrecognised timing at {pos}")
        return struct.unpack_from({0x17:"<i",0x1a:"<f"}[buf[pos+7]],buf,pos+8)[0]
    rows=[]
    for m in re.finditer(bytes.fromhex("16385874c4071b"),buf):
        n=struct.unpack_from("<I",buf,m.end())[0]
        end=m.end()+4+n
        text=buf[m.end()+4:end-1].decode("latin1")
        scene=groups[max(i for i in groups if i<m.start())]
        start=round(scalar(end,"0116ba676b9007"),3)
        length=None if buf[end+12:end+14]==bytes([1,4]) else round(scalar(end+12,"01163f7fa07907"),3)
        key=by_text.get(text)
        rows.append(dict(scene=scene, time=start, duration=length, key=key, en=text, ru=ru.get(key)))
    return rows

def training(data,voice):
    training=voice/"training_v3"
    versions={}
    for file in ("game.txt","extra_ru.txt"):
        for row in (training/file).read_text().splitlines():
            i, text=row.split(" ",1)
            versions[int(i)]=text
    names=load(voice/"streams.json")
    dat=(data/"streams/pcm/pcm.dat").read_bytes()
    count=struct.unpack_from("<I",dat)[0]
    if len(names)!=count or len(dat)!=4+count*12:
        raise ValueError("different PCM release")
    streams=[]
    with (data/"streams/pcm/pcm.wad").open("rb") as wad:
        for i in range(count):
            key,off,size=struct.unpack_from("<III",dat,4+i*12)
            entry=names[i]
            if entry["id"]!=i or entry["checksum"]!=f"{key:08x}" or (entry["name"] and checksum(entry["name"])!=entry["checksum"]):
                raise ValueError(f"audio id mismatch {i}")
            wad.seek(off)
            header=wad.read(40)
            if struct.unpack_from("<I",header,4)[0]+8!=size:
                raise ValueError(f"bad stream length at {i}")
            seconds=duration(header)
            clips=[]
            if i in versions:
                for p in sorted(training.glob(f"ru_{i}_*.wav")):
                    with wave.open(str(p),"rb") as w:
                        t=w.getnframes()/w.getframerate()
                    clips.append(dict(path=p.name,seconds=round(t,3),delta=round(t-seconds,3)))
            streams.append(dict(**entry,seconds=seconds,ru=versions.get(i),clips=clips))
    return streams

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("data",type=Path)
    parser.add_argument("voice",type=Path)
    parser.add_argument("out",type=Path)
    args=parser.parse_args()
    data,voice,out=(v.resolve() for v in (args.data,args.voice,args.out))
    if any(out.is_relative_to(folder) for folder in (data,voice)):
        raise ValueError("choose a separate review directory")
    en=load(out/"en.json")
    ru=load(Path(__file__).resolve().parents[1]/"localization/ru/ru.json")
    controls=re.compile(r'\\(?:[cb]\d+|n)|%[a-zA-Z]')
    for key,value in ru.items():
        if not value.strip() or controls.findall(en[key])!=controls.findall(value):
            raise ValueError(f"format mismatch {key}")
        value.encode("cp1251")
    rows=subs(out,en,ru)
    for row in rows:
        if row["scene"].startswith("TR_") and not row["ru"]:
            raise ValueError(f"missing intro {row}")
    save(out/"cues.json",rows)
    def clock(seconds):
        minutes, ms = divmod(round(1000*seconds),60000)
        return f"00:{minutes:02d}:{ms//1000:02d}.{ms%1000:03d}"
    for scene in ("TR_1A","TR_1B","TR_1C"):
        parts=["WEBVTT",""]
        for r in rows:
            if r["scene"]==scene:
                text=re.sub(r'\\c[0-9]', '',r["ru"]).strip()
                parts.extend([clock(r["time"])+" --> "+clock(r["time"]+r["duration"]),escape(text),""])
        (out/(scene+".ru.vtt")).write_text("\n".join(parts),encoding="utf-8")
    streams=training(data,voice)
    save(out/"streams.json",streams)
    tracks={}
    for scene in sorted({r["scene"] for r in rows}):
        tracks[scene]={}
        for suffix in ("","_Male1","_Female1"):
            path=data/"streams/music"/(checksum(scene+suffix)+".bik")
            if path.exists():
                with path.open("rb") as f:
                    tracks[scene][suffix[1:] or "default"]=[path.name,duration(f.read(40))]
    save(out/"tracks.json",tracks)
    screens=sorted({str(f.relative_to(data/"images"/locale)) for locale in ("fr","gr")
                    for f in (data/"images"/locale).rglob("*.img.xbx")})
    save(out/"screens.json",screens)
    body=['''<!doctype html><html lang="ru"><meta charset="utf-8">
<title>THUG2 · Русская локализация</title><style>
body{background:#121619;color:#f3f5eb;font:17px/1.45 system-ui;margin:auto;max-width:980px;padding:4vw}
h1,h2,a{color:#d2f66d}h2{margin-top:2em}a{margin-right:1em}
article{border-top:1px solid #384245;padding:15px 0;display:grid;grid-template-columns:1fr 1fr;gap:12px}
small{display:block;color:#abc1ca}audio{max-width:100%;height:34px}strong{color:#f9c378}
@media(max-width:600px){article{display:block}}
</style><h1>THUG2 · Русская локализация</h1>
<p>Черновик для сверки. Звук доступен у реплик обучения. Дубли из соседнего проекта, без обработки.</p>
<a href="#menu">Меню</a><a href="#intro">Вступление</a><a href="#voice">Обучение</a>
<h2 id="menu">Меню</h2>''']
    for k,v in ru.items():
        if k.startswith("mainmenu_scripts."):
            body.append(f"<article><div>{escape(en[k])}</div><div>{escape(v)}</div></article>")
    body.append('<h2 id="intro">Вступление</h2>')
    for r in rows:
        if not r["ru"]: continue
        def clean(t):
            return escape(re.sub(r'\\c\d','',t).strip())
        body.append(f'<article><div><small>{r["scene"]} · {r["time"]:.2f} с · длина {r["duration"]:.2f} с</small>{clean(r["en"])}</div><div>{clean(r["ru"])}</div></article>')
    body.append('<h2 id="voice">Обучение</h2><p>Разница в секундах указана относительно длительности исходного потока Bink.</p>')
    for r in streams:
        if not r["clips"]: continue
        body.append(f'<article><div><small>#{r["id"]} · {escape(r["name"] or r["checksum"])} · {r["seconds"]:.2f} с</small>{escape(r["ru"] or "")}</div><div>')
        for c in r["clips"]:
            url=(voice/"training_v3"/c["path"]).as_uri()
            body.append(f'<small>{escape(c["path"])} · {c["delta"]:+.2f} с</small><audio preload="none" controls src="{escape(url)}"></audio>')
        body.append("</div></article>")
    (out/"review.html").write_text("\n".join(body)+"</html>",encoding="utf-8")
    print("keys",len(en),len(ru),"cues",len(rows),sum(bool(r["ru"]) for r in rows),"tracks",len(tracks),sum(map(len,tracks.values())))
    print("streams",len(streams),"named",sum(bool(r["name"]) for r in streams),"with takes",sum(bool(r["clips"]) for r in streams),"screens",len(screens))
if __name__=="__main__":
    main()
