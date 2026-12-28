// mosaico.swift salida.png a.png b.png…: capturas de 1280×720 en dos columnas a 960 px cada una
import AppKit
let a = CommandLine.arguments, ims = a.dropFirst(2).compactMap { NSImage(contentsOfFile: $0) }
let w = 960, h = 540, col = min(2, ims.count), fil = (ims.count + 1) / 2
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w * col, pixelsHigh: h * fil, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
NSColor.black.setFill(); NSRect(x: 0, y: 0, width: w * col, height: h * fil).fill()
for (i, im) in ims.enumerated() { im.draw(in: NSRect(x: (i % 2) * w, y: (fil - 1 - i / 2) * h, width: w, height: h)) }
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[1]))
