// swift-tools-version: 5.9

import PackageDescription

let package = Package(
    name: "Haptics",
    platforms: [
        .iOS(.v15),
    ],
    products: [
        .library(
            name: "Haptics",
            targets: ["Haptics"]
        ),
    ],
    targets: [
        .target(name: "Haptics"),
    ]
)
