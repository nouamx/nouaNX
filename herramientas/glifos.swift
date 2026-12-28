// Los glifos de Sistema (Álbum, Ajustes, Usuarios, Controles, Editor de Mii): blancos, de línea fina,
// con lo secundario a media luz. nouaNX los tiñe al dibujarlos.
// Uso: swift herramientas/glifos.swift <carpeta de salida>
import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "noua-nx/recursos/icons"
let S = 192
let cs = CGColorSpace(name: CGColorSpace.sRGB)!
let G: CGFloat = 5.8 // grosor, en unidades de 100

func blanco(_ a: CGFloat) -> CGColor { CGColor(colorSpace: cs, components: [1, 1, 1, a])! }
func pt(_ x: CGFloat, _ y: CGFloat) -> CGPoint { CGPoint(x: x, y: 100 - y) } // como se lee: y hacia abajo

func dibuja(_ nombre: String, _ f: (CGContext) -> Void) {
    let c = CGContext(data: nil, width: S, height: S, bitsPerComponent: 8, bytesPerRow: 0, space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.scaleBy(x: CGFloat(S) / 100, y: CGFloat(S) / 100)
    c.setLineCap(.round); c.setLineJoin(.round); c.setLineWidth(G)
    c.setStrokeColor(blanco(1)); c.setFillColor(blanco(1))
    f(c)
    let d = CGImageDestinationCreateWithURL(URL(fileURLWithPath: "\(out)/\(nombre).png") as CFURL, UTType.png.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(d, c.makeImage()!, nil)
    CGImageDestinationFinalize(d)
}
// Borra alrededor de un trazo: lo que va detrás queda separado por un aire limpio
func aire(_ c: CGContext, _ p: CGPath, _ ancho: CGFloat) {
    c.saveGState(); c.setBlendMode(.clear); c.addPath(p); c.setLineWidth(ancho); c.strokePath(); c.addPath(p); c.fillPath(); c.restoreGState()
}

// Álbum: una imagen, con su marco, dos montañas y el sol
dibuja("sis-album") { c in
    c.addPath(CGPath(roundedRect: CGRect(x: 14, y: 14, width: 72, height: 72), cornerWidth: 14, cornerHeight: 14, transform: nil))
    c.strokePath()
    let m = CGMutablePath()
    m.move(to: pt(14, 65)); m.addArc(tangent1End: pt(40, 38), tangent2End: pt(67, 66), radius: 7); m.addLine(to: pt(67, 66))
    m.move(to: pt(58.5, 57)); m.addArc(tangent1End: pt(69, 46), tangent2End: pt(86, 64), radius: 6); m.addLine(to: pt(86, 64))
    c.addPath(m); c.strokePath()
    c.fillEllipse(in: CGRect(x: 62 - 4, y: 100 - 31 - 4, width: 8, height: 8))
}

// Ajustes: un engrane de ocho dientes
dibuja("sis-ajustes") { c in
    let o = pt(50, 50), dientes = 8, paso = 2 * CGFloat.pi / CGFloat(dientes)
    var v: [CGPoint] = []
    for i in 0..<dientes {
        let a = CGFloat(i) * paso + .pi / 2
        for (d, r) in [(-0.29, 29.5), (-0.17, 40.0), (0.17, 40.0), (0.29, 29.5)] {
            v.append(CGPoint(x: o.x + CGFloat(r) * cos(a + CGFloat(d) * paso), y: o.y + CGFloat(r) * sin(a + CGFloat(d) * paso)))
        }
    }
    let p = CGMutablePath(), n = v.count
    p.move(to: CGPoint(x: (v[n - 1].x + v[0].x) / 2, y: (v[n - 1].y + v[0].y) / 2))
    for i in 0..<n { p.addArc(tangent1End: v[i], tangent2End: v[(i + 1) % n], radius: 2.8) }
    p.closeSubpath()
    c.addPath(p); c.strokePath()
    c.strokeEllipse(in: CGRect(x: o.x - 12.5, y: o.y - 12.5, width: 25, height: 25))
}

// Usuarios: dos perfiles, el de atrás a media luz
func perfil(_ x: CGFloat, _ y: CGFloat, _ s: CGFloat) -> CGPath {
    let p = CGMutablePath()
    p.addEllipse(in: CGRect(x: x - 11 * s, y: 100 - (y + 11 * s), width: 22 * s, height: 22 * s))
    p.move(to: pt(x - 23 * s, y + 46 * s))
    p.addCurve(to: pt(x + 23 * s, y + 46 * s), control1: pt(x - 23 * s, y + 20 * s), control2: pt(x + 23 * s, y + 20 * s))
    return p
}
dibuja("sis-usuarios") { c in
    let atras = perfil(64, 24, 0.9), frente = perfil(40, 34, 1)
    c.setStrokeColor(blanco(0.5)); c.addPath(atras); c.strokePath()
    aire(c, frente, G + 9)
    c.setStrokeColor(blanco(1)); c.addPath(frente); c.strokePath()
}

// Controles: un par de mandos, cada uno con su palanca y sus botones
func mando(_ x0: CGFloat, _ izq: Bool) -> CGPath {
    let p = CGMutablePath(), x1 = x0 + 30, y0: CGFloat = 12, y1: CGFloat = 88, ro: CGFloat = 15, ri: CGFloat = 3
    let (tl, tr, br, bl) = izq ? (ro, ri, ri, ro) : (ri, ro, ro, ri)
    p.move(to: pt(x0 + tl, y0)); p.addLine(to: pt(x1 - tr, y0))
    p.addArc(tangent1End: pt(x1, y0), tangent2End: pt(x1, y0 + tr), radius: tr)
    p.addLine(to: pt(x1, y1 - br)); p.addArc(tangent1End: pt(x1, y1), tangent2End: pt(x1 - br, y1), radius: br)
    p.addLine(to: pt(x0 + bl, y1)); p.addArc(tangent1End: pt(x0, y1), tangent2End: pt(x0, y1 - bl), radius: bl)
    p.addLine(to: pt(x0, y0 + tl)); p.addArc(tangent1End: pt(x0, y0), tangent2End: pt(x0 + tl, y0), radius: tl)
    p.closeSubpath()
    return p
}
dibuja("sis-controles") { c in
    for (x0, izq) in [(15.0, true), (55.0, false)] {
        let x0 = CGFloat(x0), cx = x0 + 15
        c.setStrokeColor(blanco(1)); c.addPath(mando(x0, izq)); c.strokePath()
        let palanca: CGFloat = izq ? 35 : 62, botones: CGFloat = izq ? 62 : 35
        c.strokeEllipse(in: CGRect(x: cx - 6.5, y: 100 - palanca - 6.5, width: 13, height: 13))
        c.setFillColor(blanco(0.6))
        for (dx, dy) in [(0.0, -6.5), (6.5, 0.0), (0.0, 6.5), (-6.5, 0.0)] {
            c.fillEllipse(in: CGRect(x: cx + CGFloat(dx) - 2.6, y: 100 - (botones + CGFloat(dy)) - 2.6, width: 5.2, height: 5.2))
        }
    }
}

// Editor de Mii: las letras, macizas
dibuja("sis-mii") { c in
    let k: CGFloat = 0.33
    func q(_ x: CGFloat, _ y: CGFloat) -> CGPoint { pt(50 + (x - 138) * k, 50 + (y - 100) * k) }
    let m = CGMutablePath()
    m.move(to: q(32, 178)); m.addLine(to: q(32, 54))
    m.addArc(center: q(43, 54), radius: 11 * k, startAngle: .pi, endAngle: 0.26, clockwise: true)
    m.addArc(center: q(90, 158), radius: 5 * k, startAngle: .pi + 0.26, endAngle: -0.26, clockwise: false)
    m.addArc(center: q(137, 54), radius: 11 * k, startAngle: .pi - 0.26, endAngle: 0, clockwise: true)
    m.addLine(to: q(148, 178))
    c.setLineWidth(30 * k); c.setLineCap(.butt); c.setLineJoin(.round)
    c.addPath(m); c.strokePath()
    for x in [195.0, 243.0] {
        let x = CGFloat(x), a = q(x, 40), r = 17.5 * k
        c.fillEllipse(in: CGRect(x: a.x - r, y: a.y - r, width: 2 * r, height: 2 * r))
        c.move(to: q(x, 67)); c.addLine(to: q(x, 178)); c.setLineWidth(29 * k); c.strokePath()
    }
}

// Cartucho: la esquina cortada, su etiqueta y los contactos; el que falta, tachado
func cartucho(_ c: CGContext) {
    let p = CGMutablePath()
    p.move(to: pt(36, 12)); p.addLine(to: pt(74, 12)); p.addQuadCurve(to: pt(80, 18), control: pt(80, 12))
    p.addLine(to: pt(80, 82)); p.addQuadCurve(to: pt(74, 88), control: pt(80, 88)); p.addLine(to: pt(26, 88))
    p.addQuadCurve(to: pt(20, 82), control: pt(20, 88)); p.addLine(to: pt(20, 28)); p.closeSubpath()
    c.setLineWidth(8); c.addPath(p); c.strokePath()
    c.fill(CGRect(x: 34, y: 100 - 56, width: 32, height: 24))
    for x in [36.0, 50.0, 64.0] { c.move(to: pt(CGFloat(x), 70)); c.addLine(to: pt(CGFloat(x), 75)) }
    c.setLineWidth(6); c.strokePath()
}
dibuja("cartucho") { c in cartucho(c) }
dibuja("cartucho-falta") { c in
    cartucho(c)
    let raya = CGMutablePath(); raya.move(to: pt(10, 14)); raya.addLine(to: pt(90, 86))
    aire(c, raya, 22)
    c.setLineWidth(8); c.addPath(raya); c.strokePath()
}

// La casa del botón HOME: maciza, con su puerta, para verse bien en pequeño
dibuja("casa") { c in
    let p = CGMutablePath()
    p.move(to: pt(50, 18)); p.addLine(to: pt(88, 51)); p.addLine(to: pt(76, 51)); p.addLine(to: pt(76, 83))
    p.addLine(to: pt(24, 83)); p.addLine(to: pt(24, 51)); p.addLine(to: pt(12, 51)); p.closeSubpath()
    c.setLineWidth(8); c.addPath(p); c.drawPath(using: .fillStroke)
    let puerta = CGMutablePath()
    puerta.addPath(CGPath(roundedRect: CGRect(x: 41, y: 8, width: 18, height: 32), cornerWidth: 4, cornerHeight: 4, transform: nil))
    aire(c, puerta, 0.5)
}
print("ok")
