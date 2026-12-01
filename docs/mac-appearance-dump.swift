// nem.mac の見た目のうち、コードに値が無く macOS が値を決める物（FrameView.swift の OS の色と等幅のシステムフォント）を書き出す。
//
// ※ この台本はまだ Mac で実行していない（書いたのは Windows の上。コンパイルも確かめていない）。
//
// 使い方（Mac で 1 行。nem.win の rewrite を取り出した所で）:
//     swift docs/mac-appearance-dump.swift ~/Desktop/mac-appearance
// 出力（指定のフォルダ。省けば今のフォルダ）:
//     mac-appearance.json        明と暗の sRGB の値（#RRGGBB と不透明度）と、フォントの寸法
//     mac-appearance-light.png   見本（色の板と、等幅のシステムフォントの字）
//     mac-appearance-dark.png
// アクセント色と選択色は、実行した Mac の「システム設定 > 外観」の選びで変わる。
// 画面もファイルも出力のフォルダの外は書き換えない（nem.mac は読みも書きもしない）。

import AppKit
import CoreText

/// (nem での名前, macOS の指定, 色)。色は使う時の外観で値が決まるので、閉じた形で持つ
let colors: [(String, String, () -> NSColor)] = [
    ("fg", "textColor", { NSColor.textColor }),
    ("bg", "textBackgroundColor", { NSColor.textBackgroundColor }),
    ("cursor", "controlAccentColor", { NSColor.controlAccentColor }),
    ("region", "selectedTextBackgroundColor", { NSColor.selectedTextBackgroundColor }),
    ("match", "systemYellow 55%", { NSColor.systemYellow.withAlphaComponent(0.55) }),
    ("modeline", "labelColor 20%", { NSColor.labelColor.withAlphaComponent(0.20) }),
    ("modeline-inactive", "labelColor 7%", { NSColor.labelColor.withAlphaComponent(0.07) }),
    ("modeline-inactive-text", "secondaryLabelColor", { NSColor.secondaryLabelColor }),
    ("separator", "separatorColor", { NSColor.separatorColor }),
    ("cursor-text", "white", { NSColor.white }),
    ("minibuffer-prompt", "systemBlue", { NSColor.systemBlue }),
    ("label", "labelColor", { NSColor.labelColor }),
    ("link", "linkColor", { NSColor.linkColor }),
    ("secondary", "secondaryLabelColor", { NSColor.secondaryLabelColor }),
    ("tertiary", "tertiaryLabelColor", { NSColor.tertiaryLabelColor }),
    ("accent", "controlAccentColor", { NSColor.controlAccentColor }),
    ("code-bg", "labelColor 7%", { NSColor.labelColor.withAlphaComponent(0.07) }),
    ("quote-bg", "controlAccentColor 8%", { NSColor.controlAccentColor.withAlphaComponent(0.08) }),
    ("blue", "systemBlue", { NSColor.systemBlue }),
    ("purple", "systemPurple", { NSColor.systemPurple }),
    ("teal", "systemTeal", { NSColor.systemTeal }),
    ("green", "systemGreen", { NSColor.systemGreen }),
    ("orange", "systemOrange", { NSColor.systemOrange }),
    ("red", "systemRed", { NSColor.systemRed }),
    ("pink", "systemPink", { NSColor.systemPink }),
    ("indigo", "systemIndigo", { NSColor.systemIndigo }),
    ("brown", "systemBrown", { NSColor.systemBrown }),
    ("gray", "systemGray", { NSColor.systemGray }),
]

func srgb(_ color: NSColor) -> [String: Any] {
    guard let c = color.usingColorSpace(.sRGB) else { return ["error": "sRGB に変換できない"] }
    func byte(_ v: CGFloat) -> Int { Int((max(0, min(1, v)) * 255).rounded()) }
    let hex = String(format: "#%02X%02X%02X", byte(c.redComponent), byte(c.greenComponent), byte(c.blueComponent))
    return ["hex": hex, "alpha": Double(c.alphaComponent),
            "r": Double(c.redComponent), "g": Double(c.greenComponent), "b": Double(c.blueComponent)]
}

/// FrameView.setFont と同じ式
func metrics(_ f: NSFont) -> [String: Any] {
    let c = f as CTFont
    let a = CTFontGetAscent(c), d = CTFontGetDescent(c), l = CTFontGetLeading(c)
    let line = ceil(a + d + l) + 2
    func width(_ s: String) -> Double { Double((s as NSString).size(withAttributes: [.font: f]).width) }
    return ["fontName": f.fontName, "pointSize": Double(f.pointSize),
            "ascent": Double(a), "descent": Double(d), "leading": Double(l),
            "lineHeight": Double(line), "modeLineHeight": Double(line + 4), "minibufferHeight": Double(line + 6),
            "widthM": width("M"), "widthHiraganaA": width("あ")]
}

let outDir = URL(fileURLWithPath: CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : ".", isDirectory: true)
try FileManager.default.createDirectory(at: outDir, withIntermediateDirectories: true)

_ = NSApplication.shared

let regular = NSFont.monospacedSystemFont(ofSize: 13, weight: .regular)
let semibold = NSFont.monospacedSystemFont(ofSize: 13, weight: .semibold)

/// 今の描画の外観で、色の値を集めて見本の絵を書く
func dump(_ mode: String) throws -> [String: Any] {
    var values: [String: Any] = [:]
    let rowHeight = 24, width = 640
    let height = rowHeight * (colors.count + 2)
    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: width, pixelsHigh: height, bitsPerSample: 8,
                                     samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                     colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0),
          let context = NSGraphicsContext(bitmapImageRep: rep) else {
        throw NSError(domain: "dump", code: 1, userInfo: [NSLocalizedDescriptionKey: "見本の絵を作れない"])
    }
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = context
    NSColor.textBackgroundColor.setFill()
    NSRect(x: 0, y: 0, width: width, height: height).fill()
    let text: [NSAttributedString.Key: Any] = [.font: regular, .foregroundColor: NSColor.textColor]
    for (i, entry) in colors.enumerated() {
        let (name, system, make) = entry
        let color = make()
        var v = srgb(color)
        v["mac"] = system
        values[name] = v
        let y = height - rowHeight * (i + 1)
        color.setFill()
        NSRect(x: 8, y: y + 3, width: 60, height: rowHeight - 6).fill(using: .sourceOver)
        let label = "\(name)  (\(system))  \(v["hex"] ?? "?")  a=\(String(format: "%.2f", (v["alpha"] as? Double) ?? 0))"
        (label as NSString).draw(at: NSPoint(x: 80, y: y + 4), withAttributes: text)
    }
    ("AaMm 0123 () {} 日本語の見本  regular 13" as NSString).draw(at: NSPoint(x: 8, y: rowHeight + 4), withAttributes: text)
    (" U:--  a.c    All  L1  C0    (C)  semibold 13" as NSString)
        .draw(at: NSPoint(x: 8, y: 4), withAttributes: [.font: semibold, .foregroundColor: NSColor.textColor])
    context.flushGraphics()
    NSGraphicsContext.restoreGraphicsState()
    guard let png = rep.representation(using: .png, properties: [:]) else {
        throw NSError(domain: "dump", code: 2, userInfo: [NSLocalizedDescriptionKey: "PNG にできない"])
    }
    try png.write(to: outDir.appendingPathComponent("mac-appearance-\(mode).png"))
    return values
}

var result: [String: Any] = [
    "macOS": ProcessInfo.processInfo.operatingSystemVersionString,
    "fonts": ["regular13": metrics(regular), "semibold13": metrics(semibold)],
]
for (mode, name) in [("light", NSAppearance.Name.aqua), ("dark", NSAppearance.Name.darkAqua)] {
    guard let appearance = NSAppearance(named: name) else { continue }
    var values: [String: Any] = [:]
    var failure: Error?
    appearance.performAsCurrentDrawingAppearance {
        do { values = try dump(mode) } catch { failure = error }
    }
    if let failure { throw failure }
    result[mode] = values
}

let json = try JSONSerialization.data(withJSONObject: result, options: [.prettyPrinted, .sortedKeys])
try json.write(to: outDir.appendingPathComponent("mac-appearance.json"))
print("書き出しました: \(outDir.path)/mac-appearance.json と見本の PNG 2 枚")
