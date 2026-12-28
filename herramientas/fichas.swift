// Genera las fotos de las fichas de Sistema y homebrew (Dunas): 8 tonos, 512×512.
// Cada una lleva al centro una placa de cristal esmerilado (lo de atrás, difuminado y aclarado,
// con su orilla de luz), donde nouaNX pone el glifo o el icono de la app.
// Uso: swift herramientas/fichas.swift <carpeta de salida>
import CoreImage
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

let N = 512
let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "noua-nx/recursos/fichas"
let ctxCI = CIContext(options: [.workingColorSpace: CGColorSpace(name: CGColorSpace.sRGB)!])
let cs = CGColorSpace(name: CGColorSpace.sRGB)!

// oscuro, medio, brillante — los 5 de Sistema (como kSis) y 3 más para los homebrew
let tonos: [[UInt32]] = [
    [0x18324f, 0x2f6c93, 0x7cc9e8], // 0 álbum
    [0x22262f, 0x4b5566, 0x9fb0c6], // 1 ajustes
    [0x1d3d2c, 0x34784f, 0x8ad693], // 2 usuarios
    [0x4d1a24, 0xa53644, 0xff8484], // 3 controles
    [0x2b1a66, 0x5136b5, 0x8e6bff], // 4 mii
    [0x3d2508, 0xa8661c, 0xffc56b], // 5 ámbar
    [0x08343a, 0x1f8a8a, 0x7fe6d6], // 6 turquesa
    [0x4a1430, 0xb83a78, 0xff9ac8], // 7 rosa
]

struct Azar { var s: UInt64; mutating func f() -> CGFloat { s = s &* 6364136223846793005 &+ 1442695040888963407; return CGFloat((s >> 33) % 1_000_000) / 1_000_000 } }
func col(_ h: UInt32, _ a: CGFloat = 1) -> CGColor { CGColor(colorSpace: cs, components: [CGFloat((h >> 16) & 255) / 255, CGFloat((h >> 8) & 255) / 255, CGFloat(h & 255) / 255, a])! }
func mezcla(_ a: UInt32, _ b: UInt32, _ t: CGFloat) -> UInt32 {
    var r: UInt32 = 0
    for k in [16, 8, 0] { let x = CGFloat((a >> UInt32(k)) & 255), y = CGFloat((b >> UInt32(k)) & 255); r |= UInt32(max(0, min(255, x + (y - x) * t))) << UInt32(k) }
    return r
}
func lienzo() -> CGContext { CGContext(data: nil, width: N, height: N, bitsPerComponent: 8, bytesPerRow: 0, space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)! }
func ci(_ c: CGContext) -> CIImage { CIImage(cgImage: c.makeImage()!) }
let todo = CGRect(x: 0, y: 0, width: N, height: N)
func blur(_ i: CIImage, _ r: Double) -> CIImage { i.clampedToExtent().applyingGaussianBlur(sigma: r).cropped(to: todo) }
func sobre(_ a: CIImage, _ b: CIImage) -> CIImage { a.composited(over: b) }
func pantalla(_ a: CIImage, _ b: CIImage) -> CIImage { a.applyingFilter("CIScreenBlendMode", parameters: [kCIInputBackgroundImageKey: b]) }
func grano(_ i: CIImage, _ fuerza: CGFloat, _ semilla: CGFloat) -> CIImage {
    let n = CIFilter(name: "CIRandomGenerator")!.outputImage!.transformed(by: CGAffineTransform(translationX: semilla * 37, y: semilla * 11)).cropped(to: todo)
        .applyingFilter("CIColorMatrix", parameters: ["inputRVector": CIVector(x: fuerza, y: 0, z: 0, w: 0), "inputGVector": CIVector(x: fuerza, y: 0, z: 0, w: 0),
                                                       "inputBVector": CIVector(x: fuerza, y: 0, z: 0, w: 0), "inputAVector": CIVector(x: 0, y: 0, z: 0, w: 1),
                                                       "inputBiasVector": CIVector(x: -fuerza / 2, y: -fuerza / 2, z: -fuerza / 2, w: 0)])
    return n.applyingFilter("CIAdditionCompositing", parameters: [kCIInputBackgroundImageKey: i]).cropped(to: todo)
}
func viñeta(_ i: CIImage) -> CIImage { i.applyingFilter("CIVignette", parameters: [kCIInputIntensityKey: 0.9, kCIInputRadiusKey: 1.6]) }

// 1. Bokeh: luces desenfocadas a tres distancias
func bokeh(_ t: [UInt32], _ az: inout Azar) -> CIImage {
    let base = lienzo()
    let g = CGGradient(colorsSpace: cs, colors: [col(mezcla(t[0], 0x000000, 0.35)), col(t[0]), col(mezcla(t[0], t[1], 0.5))] as CFArray, locations: [0, 0.6, 1])!
    base.drawLinearGradient(g, start: CGPoint(x: 0, y: 0), end: CGPoint(x: CGFloat(N), y: CGFloat(N)), options: [])
    var img = ci(base)
    for (cuantas, tam, desen, luz) in [(70, (6.0, 22.0), 10.0, 0.55), (26, (24.0, 60.0), 4.0, 0.5), (7, (70.0, 130.0), 22.0, 0.35)] {
        let c = lienzo()
        for _ in 0..<cuantas {
            let r = CGFloat(tam.0) + az.f() * CGFloat(tam.1 - tam.0)
            let x = az.f() * CGFloat(N), y = az.f() * CGFloat(N) * 0.9 + CGFloat(N) * 0.1
            let h = az.f() < 0.18 ? 0xffe2b0 : mezcla(t[1], t[2], az.f())
            c.setFillColor(col(h, CGFloat(luz) * (0.45 + 0.55 * az.f())))
            c.fillEllipse(in: CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r))
            c.setStrokeColor(col(0xffffff, 0.10)); c.setLineWidth(1.5)
            c.strokeEllipse(in: CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r))
        }
        img = pantalla(blur(ci(c), desen), img)
    }
    return viñeta(img)
}

// 2. Seda: cintas de luz que se cruzan, como una exposición larga
func seda(_ t: [UInt32], _ az: inout Azar) -> CIImage {
    let base = lienzo()
    base.setFillColor(col(mezcla(t[0], 0x000000, 0.45))); base.fill(todo)
    var img = ci(base)
    for (cuantas, grosor, desen, luz) in [(4, 120.0, 46.0, 0.9), (6, 26.0, 12.0, 0.8), (5, 4.0, 2.0, 0.7)] {
        let c = lienzo()
        c.setLineCap(.round)
        for _ in 0..<cuantas {
            let y0 = az.f() * CGFloat(N), y1 = az.f() * CGFloat(N)
            let p = CGMutablePath()
            p.move(to: CGPoint(x: -60, y: y0))
            p.addCurve(to: CGPoint(x: CGFloat(N) + 60, y: y1), control1: CGPoint(x: CGFloat(N) * 0.35, y: az.f() * CGFloat(N) * 1.4 - 80), control2: CGPoint(x: CGFloat(N) * 0.65, y: az.f() * CGFloat(N) * 1.4 - 80))
            c.addPath(p)
            c.setStrokeColor(col(mezcla(t[1], t[2], az.f()), CGFloat(luz) * (0.5 + 0.5 * az.f())))
            c.setLineWidth(CGFloat(grosor) * (0.6 + 0.8 * az.f()))
            c.strokePath()
        }
        img = pantalla(blur(ci(c), desen), img)
    }
    return viñeta(img)
}

// 3. Escarcha: luz de colores tras un vidrio texturizado
func escarcha(_ t: [UInt32], _ az: inout Azar) -> CIImage {
    let c = lienzo()
    c.setFillColor(col(t[0])); c.fill(todo)
    for _ in 0..<5 {
        let x = az.f() * CGFloat(N), y = az.f() * CGFloat(N), r = 140 + az.f() * 220
        let h = az.f() < 0.25 ? 0xfff1dc : mezcla(t[1], t[2], az.f())
        let g = CGGradient(colorsSpace: cs, colors: [col(h, 0.85), col(h, 0)] as CFArray, locations: [0, 1])!
        c.drawRadialGradient(g, startCenter: CGPoint(x: x, y: y), startRadius: 0, endCenter: CGPoint(x: x, y: y), endRadius: r, options: [])
    }
    let luz = blur(ci(c), 18)
    let ruido = CIFilter(name: "CIRandomGenerator")!.outputImage!.transformed(by: CGAffineTransform(translationX: az.f() * 900, y: az.f() * 900).scaledBy(x: 4, y: 4)).cropped(to: todo)
    let textura = blur(ruido, 3).applyingFilter("CIColorControls", parameters: [kCIInputContrastKey: 2.2, kCIInputSaturationKey: 0])
    let vidrio = luz.clampedToExtent().applyingFilter("CIDisplacementDistortion", parameters: ["inputDisplacementImage": textura, kCIInputScaleKey: 70]).cropped(to: todo)
    let brillo = textura.applyingFilter("CIColorMatrix", parameters: ["inputAVector": CIVector(x: 0.07, y: 0, z: 0, w: 0), "inputBiasVector": CIVector(x: 0, y: 0, z: 0, w: -0.03)])
    return viñeta(sobre(brillo, vidrio).cropped(to: todo))
}

// 4. Dunas: capas que se pierden en la bruma, con la profundidad del lente
func dunas(_ t: [UInt32], _ az: inout Azar) -> CIImage {
    let c = lienzo()
    let cielo = CGGradient(colorsSpace: cs, colors: [col(mezcla(t[2], 0xfff0e0, 0.35)), col(t[1]), col(t[0])] as CFArray, locations: [0, 0.55, 1])!
    c.drawLinearGradient(cielo, start: CGPoint(x: 0, y: CGFloat(N)), end: CGPoint(x: 0, y: 0), options: [])
    var img = ci(c)
    let capas = 5
    for k in 0..<capas {
        let q = CGFloat(k) / CGFloat(capas - 1)
        let d = lienzo()
        let p = CGMutablePath()
        let alto = CGFloat(N) * (0.72 - 0.15 * q * 3.2 / 3), fase = az.f() * 6.28, amp = 26 + 30 * az.f(), onda = 1.2 + az.f() * 1.4
        p.move(to: CGPoint(x: 0, y: 0))
        for x in stride(from: 0, through: N, by: 8) {
            let u = CGFloat(x) / CGFloat(N)
            p.addLine(to: CGPoint(x: CGFloat(x), y: alto + amp * sin(u * onda * 3.14 + fase) + amp * 0.35 * sin(u * 7 + fase * 2)))
        }
        p.addLine(to: CGPoint(x: N, y: 0)); p.closeSubpath()
        d.addPath(p)
        let h = mezcla(mezcla(t[1], t[2], 0.5 - 0.5 * q), t[0], q * 0.9)
        let g = CGGradient(colorsSpace: cs, colors: [col(mezcla(h, 0x000000, 0.35)), col(mezcla(h, 0xffffff, 0.12 * (1 - q)))] as CFArray, locations: [0, 1])!
        d.clip(); d.drawLinearGradient(g, start: CGPoint(x: 0, y: 0), end: CGPoint(x: 0, y: alto + amp), options: [])
        img = sobre(blur(ci(d), Double(10 - 8 * q)), img)
    }
    return viñeta(img)
}

// La placa de cristal: lo de atrás difuminado y aclarado, con su orilla de luz y una sombra suave
func placa(_ i: CIImage) -> CIImage {
    let lado: CGFloat = 0.6 * CGFloat(N), r = CGRect(x: (CGFloat(N) - lado) / 2, y: (CGFloat(N) - lado) / 2, width: lado, height: lado), rad = lado * 0.24
    let forma = CGPath(roundedRect: r, cornerWidth: rad, cornerHeight: rad, transform: nil)
    let s = lienzo(); s.setFillColor(col(0x000000, 0.45)); s.addPath(CGPath(roundedRect: r.offsetBy(dx: 0, dy: -10), cornerWidth: rad, cornerHeight: rad, transform: nil)); s.fillPath()
    let sombra = blur(ci(s), 18)
    let m = lienzo(); m.setFillColor(col(0xffffff)); m.addPath(forma); m.fillPath()
    let mascara = ci(m)
    let esmerilado = blur(i, 20).applyingFilter("CIColorControls", parameters: [kCIInputSaturationKey: 1.25, kCIInputBrightnessKey: 0.06])
    let tinte = CIImage(color: CIColor(red: 1, green: 1, blue: 1, alpha: 0.14)).cropped(to: todo)
    let vidrio = sobre(tinte, esmerilado)
    let o = lienzo()
    o.addPath(forma); o.setLineWidth(3); o.replacePathWithStrokedPath(); o.clip()
    let g = CGGradient(colorsSpace: cs, colors: [col(0xffffff, 0.75), col(0xffffff, 0.12), col(0xffffff, 0.35)] as CFArray, locations: [0, 0.55, 1])!
    o.drawLinearGradient(g, start: CGPoint(x: r.minX, y: r.maxY), end: CGPoint(x: r.maxX, y: r.minY), options: [])
    let fondo = sobre(sombra, i)
    let juntos = vidrio.applyingFilter("CIBlendWithMask", parameters: [kCIInputBackgroundImageKey: fondo, kCIInputMaskImageKey: mascara])
    return sobre(ci(o), juntos).cropped(to: todo)
}

func guardar(_ i: CIImage, _ ruta: String) {
    let cg = ctxCI.createCGImage(i, from: todo, format: .RGBA8, colorSpace: cs)!
    let d = CGImageDestinationCreateWithURL(URL(fileURLWithPath: ruta) as CFURL, UTType.jpeg.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(d, cg, [kCGImageDestinationLossyCompressionQuality: 0.86] as CFDictionary)
    CGImageDestinationFinalize(d)
}

// (las otras tres, para comparar: añádelas aquí → ("bokeh", bokeh), ("seda", seda), ("escarcha", escarcha))
let familias: [(String, (([UInt32], inout Azar) -> CIImage))] = [("dunas", dunas)]
for (nombre, hace) in familias {
    let fi = 3 // la semilla de Dunas, la que se eligió
    let dir = out + "/" + nombre
    try? FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
    for (k, t) in tonos.enumerated() {
        var az = Azar(s: UInt64(1000 * fi + 17 * k + 5))
        _ = az.f()
        let foto = grano(hace(t, &az), 0.05, CGFloat(k + fi * 8))
        guardar(placa(foto), "\(dir)/\(k).jpg")
    }
    print("ok \(nombre)")
}
