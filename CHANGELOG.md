# Significant changes per release

## Unreleased

*  Add an optional mask to `Decoder.decompressTracks` to select scalar tracks and individual QVV components

## 1.1.0

*  Update ACL to 2.2.0
*  Update Emscripten toolchain to 6.0.11 and enable WASM SIMD128
*  Fix heap overflow in `Decoder.malloc`, bounds check in `Decoder.decompressTrack`, header parsing in `CompressedTracks`, and ES module imports
*  Add Node.js unit tests

## 1.0.0

*  Initial release with ACL 2.0 underneath the hood

## 0.1.1

*  Add missing CompressedTracks export

## 0.1.0

*  Add encoder and decoder support for ACL through emscripten
*  Add gltf viewer tool to preview ACL in the browser
