// Build the HD variant of small.fnt.xbx on the host. Keep the original line
// metrics, advances, special glyphs and button escapes. No TTF needed at runtime.
import Foundation
import CoreText

func check(_ ok: Bool, _ why: String) {
    if !ok { FileHandle.standardError.write(Data(("menu font: " + why + "\n").utf8)); exit(1) }
}
let args = CommandLine.arguments
check(args.count == 4, "usage: swift bake-menu-font.swift small.fnt.xbx font.ttf output.fnt")
let src = try Data(contentsOf: URL(fileURLWithPath: args[1]))
func u16(_ i: Int) -> Int { Int(src[i]) | (Int(src[i+1]) << 8) }
func u32(_ i: Int) -> Int { u16(i) | (u16(i+2) << 16) }
check(src.count >= 20 && src[4] == 1, "expected a format 1 game font")
let count = u32(8), page = 20 + count * 6, tex = page + 16
let pal = tex + 256*256, rect = pal + 1024 + 4
check(count <= 190 && src.count >= rect + 8*count && u16(page+4) == 256 && u16(page+6) == 256,
      "expected original 256x256 small.fnt.xbx")
let url = URL(fileURLWithPath: args[2]) as CFURL
guard let desc = (CTFontManagerCreateFontDescriptorsFromURL(url) as? [CTFontDescriptor])?.first else {
    throw CocoaError(.fileReadCorruptFile)
}
let scale = 4, side = 256 * scale
let font = CTFontCreateWithFontDescriptor(desc, 64, nil)
let cap = CTFontGetCapHeight(font)
check(cap > 0, "missing cap metrics")
let gray = CGColorSpaceCreateDeviceGray()
let ctx = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8, bytesPerRow: side,
                    space: gray, bitmapInfo: CGImageAlphaInfo.none.rawValue)!
ctx.setFillColor(gray: 1, alpha: 1)
ctx.setShouldSmoothFonts(false)
ctx.setShouldAntialias(true)
ctx.setShouldSubpixelPositionFonts(true)
ctx.setShouldSubpixelQuantizeFonts(false)
struct Cell {
    let code, base, w, h: Int
    var x = 0, y = 0
    var glyph: CGGlyph = 0
    var oldX = 0, oldY = 0
}
var cells = [Cell]()
let ruCodes = Array(192...255) + [168,184]
var widths = [Int:Int]()
for i in 0..<count {
    let c = u16(22+i*6)
    if ruCodes.contains(c) { continue }
    let off = rect+i*8
    let x = u16(off), y = u16(off+2), w = u16(off+4), h = u16(off+6)
    check(x+w <= 256 && y+h <= 256, "invalid source rectangle")
    if (33...126).contains(c) {
        widths[c] = w
    } else {
        cells.append(Cell(code:c, base:u16(20+i*6), w:w, h:h, oldX:x, oldY:y))
    }
}
// Match Cyrillic stems to the game's H. Keep a little tracking around
// adjacent verticals, even at the negative spacing used on the menu wheel.
func glyph(_ scalar: Int) -> CGGlyph {
    var u = UniChar(scalar), g: CGGlyph = 0
    check(CTFontGetGlyphsForCharacters(font, &u, &g, 1) && g != 0, "missing \(UnicodeScalar(scalar)!)")
    return g
}
func bounds(_ g: CGGlyph) -> CGRect {
    var id = g
    return CTFontGetBoundingRectsForGlyphs(font, .horizontal, &id, nil, 1)
}
check((48...57).allSatisfy { widths[$0] != nil } && widths[72] != nil, "missing Latin metrics")
let sx = CGFloat(widths[72]! - 2) / bounds(glyph(72)).width
let mirrors = Array("АВЕКМНОРСТХаеорсух".utf16)
let latin = Array("ABEKMHOPCTXaeopcyx".utf16)
// Bake punctuation on the same baseline as letters and digits. Include
// missing ASCII marks (e.g. quotes) used by the translation pack.
for c in Array(33...126) + ruCodes {
    let scalar = c < 128 ? c : (c == 168 ? 0x401 : c == 184 ? 0x451 : c + 0x410 - 192)
    let id = glyph(scalar)
    let box = bounds(id)
    let metric = mirrors.firstIndex(of: UInt16(scalar)).map { Int(latin[$0]) } ?? c
    let w = widths[metric] ?? max(3, Int((box.width*sx + 1.65).rounded()))
    check(w >= 3 && w <= 32, "unexpected advance for \(UnicodeScalar(scalar)!)")
    cells.append(Cell(code:c, base:21, w:w, h:24, glyph:id))
}
check(cells.count <= 256, "game font index overflow")
// A transparent gutter separates neighbours for bilinear sampling.
cells.sort { $0.h > $1.h }
var x = 1, y = 1, row = 0
var pixels = [UInt32](repeating:0x00ffffff, count:side*side)
for i in cells.indices {
    let cell = cells[i]
    if x + cell.w >= 256 { x = 1; y += row + 1; row = 0 }
    check(y + cell.h < 256, "atlas overflow at \(y)")
    cells[i].x = x; cells[i].y = y
    row = max(row, cell.h)
    if cell.glyph != 0 {
        var g = cell.glyph
        let box = bounds(g)
        let horizontal = (CGFloat(cell.w) - 1.6) / box.width
        let vertical = CGFloat(13.45) / cap
        let baseline = CGFloat(y+cell.base) - 3.45
        check(box.maxY*vertical < 17.55 && -box.minY*vertical < 6.45, "glyph exceeds cell")
        ctx.saveGState()
        ctx.translateBy(x:(CGFloat(x)+0.8)*CGFloat(scale), y:CGFloat(side)-baseline*CGFloat(scale))
        ctx.scaleBy(x:horizontal*CGFloat(scale), y:vertical*CGFloat(scale))
        var origin = CGPoint(x:-box.minX, y:0)
        CTFontDrawGlyphs(font, &g, &origin, 1, ctx)
        ctx.restoreGState()
    } else {
        for j in 0..<(cell.h*scale) {
            for k in 0..<(cell.w*scale) {
                let idx = tex + (cell.oldY+j/scale)*256 + cell.oldX+k/scale
                let p = pal + Int(src[idx])*4
                let a = min(255, Int(src[p+3])*2)
                let rgb = Int(src[p]) << 16 | Int(src[p+1]) << 8 | Int(src[p+2])
                pixels[(y*scale+j)*side + x*scale+k] = UInt32((a << 24) | rgb)
            }
        }
    }
    x += cell.w + 1
}
ctx.flush()
let mask = ctx.data!.assumingMemoryBound(to: UInt8.self)
for i in pixels.indices where mask[i] != 0 { pixels[i] = UInt32(mask[i]) << 24 | 0xffffff }
// The game treats index zero as missing except for ASCII A/a. Packing
// by height can put a digit there. Swap records after laying out the page
// so each rectangle and baseline stays with its character.
guard let first = cells.firstIndex(where: { $0.code == 65 }) else {
    throw CocoaError(.fileReadCorruptFile)
}
cells.swapAt(0, first)
check(cells.first?.code == 65 && cells.dropFirst().contains { $0.code == 48 },
      "invalid reserved slot or missing digit zero")
var out = Data()
func put16(_ n: Int) { out.append(UInt8(n & 255)); out.append(UInt8((n>>8) & 255)) }
func put32(_ n: Int) { put16(n); put16(n>>16) }
let size = 20 + 6*cells.count + 16 + pixels.count*4 + 4 + cells.count*8
put32(size); put32(1); put32(cells.count); put32(u32(12)); put32(u32(16))
for c in cells { put16(c.base); put16(c.code); put16(0) }
put32(size-out.count); put16(side); put16(side); put32(0x49554448); put32(scale)
pixels.withUnsafeBytes { out.append(contentsOf:$0) }
put32(cells.count)
for c in cells { put16(c.x); put16(c.y); put16(c.w); put16(c.h) }
check(out.count == size, "font size mismatch")
try out.write(to: URL(fileURLWithPath:args[3]), options:.atomic)
print("\(CTFontCopyPostScriptName(font)): \(cells.count) glyphs, \(side)x\(side), \(args[3])")
