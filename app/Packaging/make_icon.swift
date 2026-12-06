import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

let folder = URL(filePath: CommandLine.arguments[1], directoryHint: .isDirectory)
let space = CGColorSpace(name: CGColorSpace.sRGB)!
let heights: [CGFloat] = [0.20, 0.33, 0.47, 0.47, 0.33, 0.20]

for size in [16, 32, 128, 256, 512] {
    for density in [1, 2] {
        let pixels = size * density
        let context = CGContext(data: nil, width: pixels, height: pixels, bitsPerComponent: 8, bytesPerRow: 0,
                                space: space, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        context.scaleBy(x: CGFloat(pixels), y: CGFloat(pixels))
        let tile = CGPath(roundedRect: CGRect(x: 0.07, y: 0.07, width: 0.86, height: 0.86),
                          cornerWidth: 0.19, cornerHeight: 0.19, transform: nil)
        context.setFillColor(red: 0.085, green: 0.107, blue: 0.099, alpha: 1)
        context.addPath(tile)
        context.fillPath()
        context.setStrokeColor(red: 0.23, green: 0.30, blue: 0.26, alpha: 1)
        context.setLineWidth(0.014)
        context.addPath(tile)
        context.strokePath()

        for (index, height) in heights.enumerated() {
            let x = 0.20 + CGFloat(index) * 0.102
            context.setFillColor(red: 0.79, green: 0.93, blue: 0.52, alpha: index == 0 || index == 5 ? 0.62 : 1)
            context.addPath(CGPath(roundedRect: CGRect(x: x, y: (1 - height) / 2, width: 0.09, height: height),
                                   cornerWidth: 0.045, cornerHeight: 0.045, transform: nil))
            context.fillPath()
        }
        let suffix = density == 2 ? "@2x" : ""
        let url = folder.appending(path: "icon_\(size)x\(size)\(suffix).png")
        let destination = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)!
        CGImageDestinationAddImage(destination, context.makeImage()!, nil)
        guard CGImageDestinationFinalize(destination) else { exit(1) }
    }
}
