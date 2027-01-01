////////////////////////////////////////////////////////////////////////////////
// The MIT License (MIT)
//
// Copyright (c) 2026 Nicholas Frechette & acl-js contributors
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
////////////////////////////////////////////////////////////////////////////////

import assert from 'node:assert/strict'
import { describe, it, before } from 'node:test'

import * as ACL from '../acl-js/acl.js'

function quatFromAxisAngle(ax, ay, az, angleRad) {
  const half = angleRad * 0.5
  const s = Math.sin(half)
  const c = Math.cos(half)
  return new ACL.Quat(ax * s, ay * s, az * s, c)
}

function assertNear(actual, expected, tolerance, label) {
  assert.ok(
    Math.abs(actual - expected) <= tolerance,
    `${label}: expected ${expected}, got ${actual} (diff ${Math.abs(actual - expected)} > ${tolerance})`
  )
}

function assertQuatNear(actual, expected, tolerance, label) {
  const dot = actual.x * expected.x + actual.y * expected.y + actual.z * expected.z + actual.w * expected.w
  const sign = dot < 0 ? -1 : 1
  assertNear(actual.x * sign, expected.x, tolerance, `${label}.x`)
  assertNear(actual.y * sign, expected.y, tolerance, `${label}.y`)
  assertNear(actual.z * sign, expected.z, tolerance, `${label}.z`)
  assertNear(actual.w * sign, expected.w, tolerance, `${label}.w`)
}

describe('acl-js', () => {
  let encoder
  let decoder

  before(async () => {
    encoder = new ACL.Encoder()
    decoder = new ACL.Decoder()
    await Promise.all([encoder.isReady(), decoder.isReady()])
  })

  it('compresses and decompresses QVV transform tracks', () => {
    const numTracks = 3
    const numSamples = 30
    const sampleRate = 30.0
    const tracks = new ACL.TrackArray(numTracks, ACL.SampleType.QVV, numSamples, sampleRate)

    for (let trackIndex = 0; trackIndex < numTracks; ++trackIndex) {
      const track = tracks.at(trackIndex)
      track.description.precision = 0.0001
      track.description.shellDistance = 1.0
      if (trackIndex > 0) {
        track.description.parentIndex = trackIndex - 1
      }

      for (let sampleIndex = 0; sampleIndex < numSamples; ++sampleIndex) {
        const t = sampleIndex / (numSamples - 1)
        const angle = t * Math.PI * 0.5 * (trackIndex + 1)
        const rotation = quatFromAxisAngle(0, 1, 0, angle)
        const translation = new ACL.Vec3(trackIndex * 0.5 + t, Math.sin(t * Math.PI), -t * 0.25)
        const scale = new ACL.Vec3(1.0 + 0.1 * t, 1.0, 1.0 - 0.05 * t)
        track.at(sampleIndex).setQVV(new ACL.QVV(rotation, translation, scale))
      }
    }

    const compressed = encoder.compress(tracks)
    assert.equal(compressed.numTracks, numTracks)
    assert.equal(compressed.numSamplesPerTrack, numSamples)
    assert.equal(compressed.sampleRate, sampleRate)
    assert.equal(compressed.sampleType, ACL.SampleType.QVV)
    assert.ok(compressed.byteLength > 0 && compressed.byteLength < tracks.getRawSize())
    assert.ok(compressed.error.error < 0.01, `unexpected compression error: ${compressed.error.error}`)

    // Keep a copy with a non-zero byteOffset to verify DataView header parsing
    const padded = new Uint8Array(compressed.byteLength + 17)
    padded.set(compressed.array, 17)
    const sliced = new ACL.CompressedTracks(padded.subarray(17))
    assert.equal(sliced.numTracks, numTracks)
    assert.equal(sliced.numSamplesPerTrack, numSamples)
    assert.equal(sliced.sampleRate, sampleRate)
    assert.equal(sliced.sampleType, ACL.SampleType.QVV)

    compressed.bind(decoder)
    const decompressed = new ACL.DecompressedTracks(decoder)

    const sampleTimes = [0.0, 0.25, 0.5, tracks.duration]
    for (const sampleTime of sampleTimes) {
      decoder.decompressTracks(compressed, sampleTime, ACL.RoundingPolicy.None, decompressed)
      const data = decompressed.array
      assert.ok(data.length >= numTracks * 12)

      for (let trackIndex = 0; trackIndex < numTracks; ++trackIndex) {
        const expected = tracks.sampleTrack(trackIndex, sampleTime, ACL.RoundingPolicy.None)
        const base = trackIndex * 12
        const actualRot = new ACL.Quat(data[base + 0], data[base + 1], data[base + 2], data[base + 3])
        assertQuatNear(actualRot, expected.rotation, 0.01, `track ${trackIndex} rot @ ${sampleTime}`)
        assertNear(data[base + 4], expected.translation.x, 0.01, `track ${trackIndex} tx @ ${sampleTime}`)
        assertNear(data[base + 5], expected.translation.y, 0.01, `track ${trackIndex} ty @ ${sampleTime}`)
        assertNear(data[base + 6], expected.translation.z, 0.01, `track ${trackIndex} tz @ ${sampleTime}`)
        assertNear(data[base + 8], expected.scale.x, 0.01, `track ${trackIndex} sx @ ${sampleTime}`)
        assertNear(data[base + 9], expected.scale.y, 0.01, `track ${trackIndex} sy @ ${sampleTime}`)
        assertNear(data[base + 10], expected.scale.z, 0.01, `track ${trackIndex} sz @ ${sampleTime}`)
      }
    }

    // Decompress a single track and check bounds validation
    decompressed.array.fill(0)
    decoder.decompressTrack(compressed, 1, 0.5, ACL.RoundingPolicy.Nearest, decompressed)
    const expectedSingle = tracks.sampleTrack(1, 0.5, ACL.RoundingPolicy.Nearest)
    const singleBase = 1 * 12
    assertNear(decompressed.array[singleBase + 4], expectedSingle.translation.x, 0.01, 'single track tx')
    assert.throws(() => decoder.decompressTrack(compressed, -1, 0.5, ACL.RoundingPolicy.None, decompressed), RangeError)
    assert.throws(() => decoder.decompressTrack(compressed, numTracks, 0.5, ACL.RoundingPolicy.None, decompressed), RangeError)

    compressed.dispose()
    decompressed.dispose()
  })

  it('compresses and decompresses scalar Float tracks', () => {
    const numTracks = 4
    const numSamples = 60
    const sampleRate = 60.0
    const tracks = new ACL.TrackArray(numTracks, ACL.SampleType.Float, numSamples, sampleRate)

    for (let trackIndex = 0; trackIndex < numTracks; ++trackIndex) {
      const track = tracks.at(trackIndex)
      track.description.precision = 0.0001

      for (let sampleIndex = 0; sampleIndex < numSamples; ++sampleIndex) {
        const t = sampleIndex / (numSamples - 1)
        const value = trackIndex === 0 ? 42.0 : Math.sin(t * Math.PI * (trackIndex + 1)) * 10.0
        track.at(sampleIndex).setFloat(value)
      }
    }

    const compressed = encoder.compress(tracks)
    assert.equal(compressed.numTracks, numTracks)
    assert.equal(compressed.numSamplesPerTrack, numSamples)
    assert.equal(compressed.sampleRate, sampleRate)
    assert.equal(compressed.sampleType, ACL.SampleType.Float)
    assert.ok(compressed.byteLength > 0 && compressed.byteLength < tracks.getRawSize())
    assert.ok(compressed.error.error < 0.005, `unexpected scalar error: ${compressed.error.error}`)

    compressed.bind(decoder)
    const decompressed = new ACL.DecompressedTracks(decoder)

    for (const sampleTime of [0.0, 0.33, 0.75, tracks.duration]) {
      decoder.decompressTracks(compressed, sampleTime, ACL.RoundingPolicy.None, decompressed)
      const data = decompressed.array
      for (let trackIndex = 0; trackIndex < numTracks; ++trackIndex) {
        const expected = tracks.sampleTrack(trackIndex, sampleTime, ACL.RoundingPolicy.None)
        assertNear(data[trackIndex], expected, 0.005, `scalar track ${trackIndex} @ ${sampleTime}`)
      }
    }

    decompressed.array.fill(0)
    decoder.decompressTrack(compressed, 2, 0.5, ACL.RoundingPolicy.None, decompressed)
    const expectedScalar = tracks.sampleTrack(2, 0.5, ACL.RoundingPolicy.None)
    assertNear(decompressed.array[2], expectedScalar, 0.005, 'single scalar track')

    compressed.dispose()
    decompressed.dispose()
  })

  it('selects QVV components without a change to the output indices', () => {
    // Cross a group of 16 tracks. Include default, constant and animated samples.
    const tracks = new ACL.TrackArray(19, ACL.SampleType.QVV, 12, 30)
    for (let i = 0; i < tracks.numTracks; ++i) {
      const track = tracks.at(i)
      for (let j = 0; j < tracks.numSamplesPerTrack; ++j) {
        const t = i % 3 === 0 ? 0 : i % 3 === 1 ? 0.5 : j / 12
        track.at(j).setQVV(new ACL.QVV(quatFromAxisAngle(0, 1, 0, t),
          new ACL.Vec3(t, 2 * t, 0), new ACL.Vec3(1, 1, 1 + t)))
      }
    }

    const clip = encoder.compress(tracks)
    clip.bind(decoder)
    const output = new ACL.DecompressedTracks(decoder)
    const decode = mask => decoder.decompressTracks(clip, 0.15, ACL.RoundingPolicy.None, output, mask)
    const full = decode().array.slice()
    const dense = new Uint8Array(clip.numTracks + 1).subarray(1)
    for (let i = 0; i < dense.length; ++i) dense[i] = i % 8
    const sparse = new Uint8Array(clip.numTracks)
    sparse[0] = ACL.TrackMask.All
    sparse[7] = ACL.TrackMask.Rotation | ACL.TrackMask.Translation
    sparse[17] = ACL.TrackMask.Scale

    for (const mask of [dense, sparse]) {
      output.array.fill(-10)
      assert.equal(decode(mask), output)
      for (let i = 0; i < mask.length; ++i) {
        for (let component = 0; component < 3; ++component) {
          const offset = i * 12 + component * 4
          const count = component === 0 ? 4 : 3
          const enabled = mask[i] & (1 << component)
          for (let j = offset; j < offset + count; ++j) {
            assert.equal(output.array[j], enabled ? full[j] : -10, `track ${i}, component ${component}`)
          }
        }
      }
    }
    assert.deepEqual(decode().array, full)
    output.dispose()
    clip.dispose()
  })

  it('checks the mask and preserves values in a reused scalar buffer', () => {
    const tracks = new ACL.TrackArray(3, ACL.SampleType.Float, 4, 30)
    for (let i = 0; i < 3; ++i) {
      for (let j = 0; j < 4; ++j) tracks.at(i).at(j).setFloat(10 + i + j)
    }
    const clip = encoder.compress(tracks)
    clip.bind(decoder)
    const output = new ACL.DecompressedTracks(decoder)
    const decode = mask => decoder.decompressTracks(clip, 0, ACL.RoundingPolicy.None, output, mask)
    assert.throws(() => decode([1, 1, 1]), TypeError)
    assert.throws(() => decode(new Uint8Array(2)), RangeError)
    assert.throws(() => decode(new Uint8Array(4)), RangeError)
    assert.equal(output.byteLength, 0)

    const mask = new Uint8Array([ACL.TrackMask.Float, ACL.TrackMask.None, ACL.TrackMask.Float])
    assert.deepEqual([...decode(mask).array.slice(0, 3)], [10, 0, 12])
    output.array.fill(-1)
    mask.fill(0)
    mask[1] = 1
    assert.deepEqual([...decode(mask).array.slice(0, 3)], [-1, 11, -1])
    mask.fill(0)
    assert.deepEqual([...decode(mask).array.slice(0, 3)], [-1, 11, -1])
    assert.deepEqual([...decode().array.slice(0, 3)], [10, 11, 12])
    output.dispose()
    clip.dispose()
  })
})
