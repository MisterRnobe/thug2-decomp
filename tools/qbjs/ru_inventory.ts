// Read-only pass over game archives in the same order as unpack_game.ts.
import {readFileSync as read, writeFileSync, readdirSync, mkdirSync} from "node:fs";
import {join,resolve,relative} from "node:path";
import * as prx from "thug2-level-converter-core/level_port/prx.ts";
import {Localizer,notLocalised,stringLiterals} from "./localize.ts";
import {readIR} from "./reader.ts";
import {scriptBytes} from "./game_scripts.ts";

if(process.argv.length!==4) throw Error("Expected Data folder and output directory");
const data=resolve(process.argv[2]),dest=resolve(process.argv[3]),pre=join(data,"pre");
if(!relative(data,dest).startsWith("..")) throw Error("Choose output outside Data");
mkdirSync(dest,{recursive:true});
const save=(name:string,obj:unknown)=>writeFileSync(join(dest,name+".json"),JSON.stringify(obj,null,2)+"\n");
function applyPatch(archive: Buffer, patch: Buffer): Buffer {
    const patchedSize = patch.readUInt32LE(0);
    const count = patch.readUInt32LE(4);
    const out = Buffer.alloc(Math.max(patchedSize, archive.length));
    archive.copy(out);
    let at = 8;
    for (let k = 0; k < count; k++) {
        const offset = patch.readUInt32LE(at);
        const length = patch.readUInt32LE(at + 4);
        patch.copy(out, offset, at + 8, at + 8 + length);
        at += 8 + length;
    }
    return out.subarray(0, out.readUInt32LE(0));
}
const archives=readdirSync(pre).filter(n=>/\.(prx|pre|prf|prd|ppf|ppd)$/i.test(n));
const archivePath=(name:string)=>join(pre,name);
const readFileSync=read;
const lower = new Map(archives.map((name) => [name.toLowerCase(), name]));
// The French and German archives (complete, or a patch for the English one): their scripts by archive and name -
// the text tables are made from them (localize.ts). They aren't unpacked: the rest of their files are English's,
// and the English scripts with a language's table are that language's.
const LANGUAGES: { [kind: string]: string } = { ".prf": "fr", ".ppf": "fr", ".prd": "de", ".ppd": "de" };
const localized = new Map<string, { [language: string]: Buffer }>(); // ("<archive stem>|<name>", lower case)
for (const name of archives) {
    const kind = name.slice(-4).toLowerCase();
    const language = LANGUAGES[kind];
    if (!language) continue;
    const stem = name.replace(/\.[^.]+$/, "");
    let bytes: Buffer;
    if (kind === ".prf" || kind === ".prd") bytes = readFileSync(archivePath(name));
    else {
        // (a patch: used only when there's no complete localised archive)
        const english = lower.get(`${stem}.prx`.toLowerCase());
        if (lower.has(`${stem}${kind === ".ppf" ? ".prf" : ".prd"}`.toLowerCase()) || !english) continue;
        bytes = applyPatch(readFileSync(archivePath(english)), readFileSync(archivePath(name)));
    }
    for (const entry of prx.readArchive(bytes).entries) {
        if (!/\.qb$/i.test(entry.name)) continue;
        const key = `${stem}|${entry.name}`.toLowerCase();
        localized.set(key, { ...localized.get(key), [language]: prx.entryData(entry) });
    }
}
const localizer = new Localizer();
const seen=new Set<string>(),sources:Record<string,string[]>={},errors:string[]=[];
let scripts=0;
function add(name:string,raw:Buffer,versions:Record<string,Buffer>={}) {
    name=name.replaceAll("/","\\").toLowerCase();
    if(notLocalised(name))return;
    const source="Data\\"+name;
    try {
        const bytes=scriptBytes(name,raw), ir=readIR(bytes,source);
        if(name.endsWith("cutscene_subtitles.qb"))writeFileSync(join(dest,"subtitles.qb"),bytes);
        const langs=Object.fromEntries(Object.entries(versions).map(([lang,b])=>[lang,readIR(scriptBytes(name,b),source)]));
        localizer.localize(source,ir,langs,bytes===raw?undefined:readIR(raw,source));
        for(const {literal} of stringLiterals(ir)) if(literal.token) {
            const files=sources[literal.token]??=[];
            if(!files.includes(name))files.push(name);
        }
        scripts++;
    } catch(e) {errors.push(name+" "+String(e));}
}
for(const archive of archives.filter(n=>/\.(prx|pre)$/i.test(n))) {
    for(const entry of prx.readArchive(read(archivePath(archive))).entries) {
        if(!/\.qb$/i.test(entry.name))continue;
        seen.add(entry.name.replaceAll("/","\\").toLowerCase());
        add(entry.name,prx.entryData(entry),localized.get((archive.slice(0,-4)+"|"+entry.name).toLowerCase()));
    }
}
for(const file of readdirSync(data,{recursive:true,encoding:"utf8"})) {
    if(/\.qb$/i.test(file)&&!seen.has(file.replaceAll("/","\\").toLowerCase()))add(file,read(join(data,file)));
}
for(const [lang,rows] of Object.entries(localizer.tables)) {
    save(lang,rows);
    console.log(lang,Object.keys(rows).length);
}
save("sources",sources);
save("report",{scripts,errors,leftOut:localizer.leftOut});
console.log(scripts,errors.length,errors.slice(0,2));
