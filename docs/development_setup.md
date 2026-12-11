# Getting started

To contribute to or build `acl-js`, you must first set up your environment.

## Setting up your environment

1. Install CMake 3.5+, Python 3, Node.js 18+, and Emscripten SDK 6.0.11 (or use the `emscripten/emsdk:6.0.11` Docker image).
2. Run `git submodule update --init --recursive` to get the external submodules (such as ACL and RTM).
3. Generate the build files with: `python3 make.py` (output under `./build`).
4. Build with: `python3 make.py -build` (output under `./bin`).
5. Run the unit tests with: `python3 make.py -unit_test`.

*Above steps have been tested under macOS and Linux.*

## Commit message format

This library uses the [Angular commit message format](https://github.com/angular/angular/blob/main/CONTRIBUTING.md#commit).
