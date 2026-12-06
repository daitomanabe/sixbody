// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "SIXBODY",
    platforms: [.macOS(.v14)],
    products: [.executable(name: "SIXBODY", targets: ["SixbodyApp"])],
    targets: [
        .target(
            name: "SixbodyBridge",
            path: ".",
            sources: [
                "app/Bridge/SixbodyBridge.cpp",
                "backends/simulator/pcm.cpp",
                "backends/simulator/render.cpp",
                "dsp/simulator.cpp"
            ],
            publicHeadersPath: "app/Bridge/include",
            cxxSettings: [.headerSearchPath("dsp"), .headerSearchPath("backends/simulator")]
        ),
        .executableTarget(name: "SixbodyApp", dependencies: ["SixbodyBridge"], path: "app/Sources")
    ],
    cxxLanguageStandard: .cxx20
)
