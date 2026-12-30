// swift herramientas/iconos-datos.swift <carpeta>: los iconos de la cápsula de información (blanco sobre nada, 96 x 96)
import AppKit
func icono(_ nombre: String, _ dibuja: (CGContext) -> Void) {
    let c = CGContext(data: nil, width: 96, height: 96, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.translateBy(x: 0, y: 96); c.scaleBy(x: 1, y: -1) // y hacia abajo
    c.setFillColor(.white); c.setStrokeColor(.white)
    dibuja(c)
    try! NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[1] + "/" + nombre + ".png"))
}
func caja(_ c: CGContext, _ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ r: CGFloat) { c.addPath(CGPath(roundedRect: CGRect(x: x, y: y, width: w, height: h), cornerWidth: r, cornerHeight: r, transform: nil)); c.fillPath() }
icono("microsd") { c in // llena, con la esquina cortada, la muesca y los contactos
    let p = CGMutablePath()
    let v: [(CGFloat, CGFloat)] = [(20, 10), (56, 10), (68, 24), (68, 38), (76, 47), (76, 86), (20, 86)]
    p.move(to: CGPoint(x: 38, y: 10))
    for i in 1...v.count { let a = v[i % v.count], b = v[(i + 1) % v.count]; p.addArc(tangent1End: CGPoint(x: a.0, y: a.1), tangent2End: CGPoint(x: b.0, y: b.1), radius: i > 1 && i < 5 ? 3 : i == 1 ? 4 : 8) }
    p.closeSubpath()
    c.addPath(p); c.fillPath()
    c.setBlendMode(.clear)
    for i in 0..<3 { caja(c, 29 + CGFloat(i) * 11, 19, 6, 17, 2) }
}
icono("consola") { c in // la consola: la pantalla hueca y los controles llenos
    caja(c, 2, 24, 92, 48, 16)
    c.setBlendMode(.clear)
    caja(c, 26, 31, 44, 34, 3)
    c.fillEllipse(in: CGRect(x: 9, y: 34, width: 10, height: 10))
    c.fillEllipse(in: CGRect(x: 77, y: 51, width: 10, height: 10))
}
