# GEMINI.md

This file gives guidance to Gemini when you work with code in this repository.

## Overview

`acl-js` (`@nfrechette/acl`) is a JavaScript and WebAssembly module that wraps the C++11 [Animation Compression Library](https://github.com/nfrechette/acl) (ACL). Emscripten compiles the C++ encoder (`acl-js/src-encoder-cpp/`) and decoder (`acl-js/src-decoder-cpp/`) into standalone `.wasm` files with no Emscripten JS runtime. `make.py` embeds each `.wasm` binary as a hex string in `acl-js/src-js/encoder.wasm.js` and `acl-js/src-js/decoder.wasm.js`. The JavaScript public API lives in `acl-js/acl.js` and `acl-js/src-js/`.

Submodules live in `external/acl` (ACL, which contains `external/rtm`) and `tools/gltf_viewer` ([three-gltf-viewer](https://github.com/nfrechette/three-gltf-viewer/tree/nfrechette/experimental-acl), a three.js glTF viewer demo).

## Build & test

Everything goes through `make.py` (wraps `emcmake cmake` and `cmake --build`). Run `git submodule update --init --recursive` first. Build files go to `./build`, installed `.wasm` binaries go to `./bin`, and `npm pack` output goes to `./staging`.

```bash
python3 make.py                      # generate build files only
python3 make.py -build               # build the .wasm files and patch encoder.wasm.js and decoder.wasm.js (Release by default)
python3 make.py -build -config Debug
python3 make.py -clean -build        # clean rebuild
python3 make.py -unit_test           # run unit tests
python3 make.py -pack                # build, stage the NPM package, and run npm pack
```

Builds use `-Wall -Wextra -Wshadow -Werror`, `-fno-rtti`, `-fno-exceptions`, `-msimd128`, and C++11 (`CMAKE_CXX_STANDARD 11`) -- warnings break the build.

## Architecture & conventions

- **Standalone WASM**: `acl-js/src-encoder-cpp` and `acl-js/src-decoder-cpp` each build a standalone `.wasm` reactor file (`CMAKE_EXECUTABLE_SUFFIX .wasm`, `--no-entry`) with `ALLOW_MEMORY_GROWTH=1` and exported `_initialize`, `malloc`, and `free`. Do not rely on the Emscripten JS runtime.
- **C ABI boundary**: `encoder.h` and `decoder.h` export `extern "C"` functions with `EMSCRIPTEN_KEEPALIVE` (`compress`, `decompress_tracks`, `decompress_track`). Negative return values indicate errors.
- **Manual WASM heap management**: WASM cannot read JS heap memory. `Encoder` and `Decoder` allocate buffers on the WASM heap with `malloc`/`free` and copy data across the boundary. `WASMMemory` tracks heap growth through `emscripten_notify_memory_growth` and a generation counter.
- **Two track types**: transform tracks (`QVV`, `acl::track_type8::vqvf`) and scalar float tracks (`Float`, `acl::track_type8::float1f`). `CompressedTracks` parses the ACL binary header directly in JavaScript.
- **License header**: every source file (`.h`, `.cpp`, `.js`) starts with the MIT license banner.
- **Formatting**: follow `.editorconfig` (tabs with width 4 for C++, Python, and CMake; 2 spaces for JS and JSON; LF line endings).

## Communication style

Write in ASD-STE100 (Simplified Technical English). This applies to what you say to the user, to
commit messages, to pull requests, and to comments and documents in the tree. Identifiers in code keep their names;
the specification controls prose only.

- **One word, one meaning, one part of speech.** Do not use a noun as a verb. Write "measure the
  function", not "benchmark the function".
- **Use the approved word when there is one.** Write "start", not "kick off"; "remove", not "strip
  out"; "let", not "permit". The technical nouns of this tree -- track, sample, clip, encoder,
  decoder, heap, buffer, module, binding -- are technical names and are approved by that rule.
- **Active voice, and name the agent.** Write "the decoder writes the sample", not "the sample
  is written". Use the passive voice only when the agent is not known or is not important.
- **Short sentences.** Maximum 20 words in an instruction, 25 in a description. Write one
  instruction in one sentence.
- **Do not use the -ing form as a noun or as an adjective.** Write "the code that loads", not
  "the loading code"; write "to clear the track", not "clearing the track".
- **Keep the articles and the helper words.** Write "the error on the output track", not "error on
  output track". Text that drops them is not faster to read.
- **Present tense, no figures of speech, and no words that carry an opinion.** A number is
  "5% lower", not "disappointing".
- **No Unicode characters** in comments, string literals, documents, commit messages, or pull
  requests. Use only ASCII. For example, use `<->` instead of `↔`, `--` instead of `—`, `->`
  instead of `→`. STE does not permit a Unicode dash either.

## Commit messages and pull requests

Commits and pull requests use the
[Angular commit message format](https://github.com/angular/angular/blob/main/CONTRIBUTING.md#commit).
No tool enforces the format, so check each message yourself. The main branch is `develop`.

```
<type>(<scope>): <summary>

<body>

<footer>
```

- **Header** (required): `<type>(<scope>): <summary>`. The scope is optional.
  - `type` is one of: `build`, `ci`, `docs`, `feat`, `fix`, `perf`, `refactor`, `test`. This repo
    also uses `chore` (for example `chore(ci): ...`) and `style` (for a change with no effect on
    behavior, such as a rename or a move).
  - `scope` names the area of the change. Scopes include `encoder`, `decoder`, `js`, `wasm`,
    `tests`, `tools`, and `ci`.
  - `summary` uses the imperative, present tense ("add", not "added" or "adds"). Do not capitalize
    the first letter. Do not put a period at the end.
- **Body**: use the imperative, present tense. Explain the motivation for the change. Compare the
  new behavior with the previous behavior when that helps.
- **Footer**: put breaking changes (`BREAKING CHANGE: <description>`), deprecations
  (`DEPRECATED: <description>`), and issue references (`Fixes #<number>`) here.

A pull request is merged with a merge commit. The pull request title becomes the header of that
merge commit, with the pull request number added (for example `feat: add support for ACL 2.2 (#12)`).
Thus the pull request title must also use the `<type>(<scope>): <summary>` format, and each commit
in the pull request must use it too. The pull request description follows the
body rules above. Record notable changes in `CHANGELOG.md`.
