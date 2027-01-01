////////////////////////////////////////////////////////////////////////////////
// The MIT License (MIT)
//
// Copyright (c) 2020 Nicholas Frechette & acl-js contributors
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

#include "decoder.h"

#include <acl/core/track_writer.h>
#include <acl/decompression/decompress.h>

#include <cstdint>

// These bits match TrackMask in decoder.js.
constexpr uint8_t mask_rotation = 1;
constexpr uint8_t mask_translation = 2;
constexpr uint8_t mask_scale = 4;
constexpr uint8_t mask_qvv = mask_rotation | mask_translation | mask_scale;
constexpr uint8_t mask_float = 1;

struct scalar_decompression_settings final : public acl::decompression_settings
{
	static constexpr bool is_track_type_supported(acl::track_type8 type) { return type == acl::track_type8::float1f; }
};

struct scalar_track_writer : public acl::track_writer
{
	float* output;

	scalar_track_writer(float* output_)
		: output(output_)
	{
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_float1(uint32_t track_index, rtm::scalarf_arg0 value)
	{
		output[track_index] = rtm::scalar_cast(value);
	}
};

struct transform_track_writer final : public acl::track_writer
{
	rtm::vqvf* output;
	const uint8_t* mask;

	transform_track_writer(rtm::vqvf* output_, const uint8_t* mask_)
		: output(output_)
		, mask(mask_)
	{
	}

	RTM_FORCE_INLINE bool skip_track_rotation(uint32_t track_index) const
	{
		return mask != nullptr && (mask[track_index] & mask_rotation) == 0;
	}

	RTM_FORCE_INLINE bool skip_track_translation(uint32_t track_index) const
	{
		return mask != nullptr && (mask[track_index] & mask_translation) == 0;
	}

	RTM_FORCE_INLINE bool skip_track_scale(uint32_t track_index) const
	{
		return mask != nullptr && (mask[track_index] & mask_scale) == 0;
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_rotation(uint32_t track_index, rtm::quatf_arg0 rotation)
	{
		output[track_index].rotation = rotation;
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_translation(uint32_t track_index, rtm::vector4f_arg0 translation)
	{
		output[track_index].translation = translation;
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_scale(uint32_t track_index, rtm::vector4f_arg0 scale)
	{
		output[track_index].scale = scale;
	}
};

struct masked_scalar_track_writer final : public scalar_track_writer
{
	const uint8_t* mask;

	masked_scalar_track_writer(float* output_, const uint8_t* mask_)
		: scalar_track_writer(output_)
		, mask(mask_)
	{
	}

	RTM_FORCE_INLINE bool skip_track_float1(uint32_t track_index) const
	{
		return (mask[track_index] & mask_float) == 0;
	}
};

struct single_scalar_track_writer final : public acl::track_writer
{
	float* output;

	single_scalar_track_writer(float* output_)
		: output(output_)
	{
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_float1(uint32_t track_index, rtm::scalarf_arg0 value)
	{
		(void)track_index;
		*output = rtm::scalar_cast(value);
	}
};

struct single_transform_track_writer final : public acl::track_writer
{
	rtm::vqvf* output;
	uint8_t components;

	single_transform_track_writer(rtm::vqvf* output_, uint8_t components_ = mask_qvv)
		: output(output_)
		, components(components_)
	{
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_rotation(uint32_t track_index, rtm::quatf_arg0 rotation)
	{
		(void)track_index;
		if ((components & mask_rotation) != 0)
			output->rotation = rotation;
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_translation(uint32_t track_index, rtm::vector4f_arg0 translation)
	{
		(void)track_index;
		if ((components & mask_translation) != 0)
			output->translation = translation;
	}

	RTM_FORCE_INLINE void RTM_SIMD_CALL write_scale(uint32_t track_index, rtm::vector4f_arg0 scale)
	{
		(void)track_index;
		if ((components & mask_scale) != 0)
			output->scale = scale;
	}
};

// A single-track seek scans the metadata of earlier tracks. Return capacity + 1
// for a dense mask so the caller can use one pass through the clip instead.
template<size_t capacity>
static uint32_t collect_tracks(const uint8_t* mask, uint32_t num_tracks, uint8_t components, uint32_t (&indices)[capacity])
{
	uint32_t count = 0;
	for (uint32_t i = 0; i < num_tracks; ++i)
	{
		if ((mask[i] & components) == 0)
			continue;
		if (count == capacity)
			return count + 1;
		indices[count++] = i;
	}
	return count;
}

int decompress_tracks(const unsigned char* compressed_buffer, size_t compressed_buffer_size, float sample_time, int rounding_policy, unsigned char* output_buffer, size_t output_buffer_size)
{
	return decompress_tracks_masked(compressed_buffer, compressed_buffer_size, sample_time, rounding_policy, output_buffer, output_buffer_size, nullptr, 0);
}

int decompress_tracks_masked(const unsigned char* compressed_buffer, size_t compressed_buffer_size, float sample_time, int rounding_policy, unsigned char* output_buffer, size_t output_buffer_size, const unsigned char* mask, size_t mask_size)
{
	if (compressed_buffer == nullptr)
		return -1;	// Invalid argument

	const acl::compressed_tracks* compressed_tracks = reinterpret_cast<const acl::compressed_tracks*>(compressed_buffer);
	if (compressed_tracks->is_valid(false).any())
		return -2;	// Compressed data is corrupted or invalid

	if (mask_size != (mask == nullptr ? 0 : compressed_tracks->get_num_tracks()))
		return -6;	// The mask needs one byte per track

	const acl::track_type8 track_type = compressed_tracks->get_track_type();
	if (track_type == acl::track_type8::vqvf)
	{
		// A transform clip
		if (compressed_buffer_size < compressed_tracks->get_size())
			return -1;	// Invalid compressed clip buffer

		const uint32_t num_tracks = compressed_tracks->get_num_tracks();
		const size_t expected_output_buffer_size = num_tracks * sizeof(rtm::vqvf);
		if (output_buffer_size < expected_output_buffer_size)
			return -3;	// Output buffer is too small

		if (!acl::is_aligned_to(output_buffer, alignof(rtm::vqvf)))
			return -4;	// Output buffer isn't aligned properly

		acl::decompression_context<acl::default_transform_decompression_settings> context;
		if (!context.initialize(*compressed_tracks))
			return -5;	// Failed to initialize our context

		const acl::sample_rounding_policy rounding_policy_ = static_cast<acl::sample_rounding_policy>(rounding_policy);
		context.seek(sample_time, rounding_policy_);

		rtm::vqvf* output_buffer_ = reinterpret_cast<rtm::vqvf*>(output_buffer);
		if (mask != nullptr)
		{
			// Use at most eight seeks and no more than a quarter of the tracks.
			constexpr uint32_t max_seeks = 8;
			uint32_t indices[max_seeks];
			const uint32_t count = collect_tracks(mask, num_tracks, mask_qvv, indices);
			if (count <= max_seeks && count * 4 <= num_tracks)
			{
				for (uint32_t i = 0; i < count; ++i)
				{
					const uint32_t index = indices[i];
					single_transform_track_writer writer(output_buffer_ + index, mask[index]);
					context.decompress_track(index, writer);
				}
				return 0;
			}
		}

		transform_track_writer pose_writer(output_buffer_, mask);
		context.decompress_tracks(pose_writer);

		return 0;
	}
	else if (track_type == acl::track_type8::float1f)
	{
		// A scalar clip
		if (compressed_buffer_size < compressed_tracks->get_size())
			return -1;	// Invalid compressed tracks buffer

		const uint32_t num_tracks = compressed_tracks->get_num_tracks();
		const size_t expected_output_buffer_size = num_tracks * sizeof(float);
		if (output_buffer_size < expected_output_buffer_size)
			return -3;	// Output buffer is too small

		if (!acl::is_aligned_to(output_buffer, alignof(float)))
			return -4;	// Output buffer isn't aligned properly

		acl::decompression_context<scalar_decompression_settings> context;
		if (!context.initialize(*compressed_tracks))
			return -5;	// Failed to initialize our context

		const acl::sample_rounding_policy rounding_policy_ = static_cast<acl::sample_rounding_policy>(rounding_policy);
		context.seek(sample_time, rounding_policy_);

		float* output_buffer_ = reinterpret_cast<float*>(output_buffer);
		if (mask == nullptr)
		{
			scalar_track_writer track_writer(output_buffer_);
			context.decompress_tracks(track_writer);
		}
		else
		{
			uint32_t indices[1];
			const uint32_t count = collect_tracks(mask, num_tracks, mask_float, indices);
			if (count == 1)
			{
				single_scalar_track_writer writer(output_buffer_ + indices[0]);
				context.decompress_track(indices[0], writer);
			}
			else if (count > 1)
			{
				masked_scalar_track_writer track_writer(output_buffer_, mask);
				context.decompress_tracks(track_writer);
			}
		}

		return 0;
	}
	else
	{
		// An unsupported track type
		return -10;
	}
}

int decompress_track(const unsigned char* compressed_buffer, size_t compressed_buffer_size, float sample_time, int rounding_policy, int track_index, unsigned char* output_buffer, size_t output_buffer_size)
{
	if (compressed_buffer == nullptr)
		return -1;	// Invalid argument

	const acl::compressed_tracks* compressed_tracks = reinterpret_cast<const acl::compressed_tracks*>(compressed_buffer);
	if (compressed_tracks->is_valid(false).any())
		return -2;	// Compressed data is corrupted or invalid

	const acl::track_type8 track_type = compressed_tracks->get_track_type();
	if (track_type == acl::track_type8::vqvf)
	{
		// A transform clip
		if (compressed_buffer_size < compressed_tracks->get_size())
			return -1;	// Invalid compressed clip buffer

		if (output_buffer_size < sizeof(rtm::vqvf))
			return -3;	// Output buffer is too small

		if (!acl::is_aligned_to(output_buffer, alignof(rtm::vqvf)))
			return -4;	// Output buffer isn't aligned properly

		const uint32_t num_tracks = compressed_tracks->get_num_tracks();
		if (static_cast<uint32_t>(track_index) >= num_tracks)
			return -5;	// Invalid transform index

		acl::decompression_context<acl::default_transform_decompression_settings> context;
		if (!context.initialize(*compressed_tracks))
			return -6;	// Failed to initialize our context

		const acl::sample_rounding_policy rounding_policy_ = static_cast<acl::sample_rounding_policy>(rounding_policy);
		context.seek(sample_time, rounding_policy_);

		rtm::vqvf* output_buffer_ = reinterpret_cast<rtm::vqvf*>(output_buffer);
		single_transform_track_writer track_writer(output_buffer_);
		context.decompress_track(static_cast<uint32_t>(track_index), track_writer);

		return 0;
	}
	else if (track_type == acl::track_type8::float1f)
	{
		// A scalar clip
		if (compressed_buffer_size < compressed_tracks->get_size())
			return -1;	// Invalid compressed tracks buffer

		if (output_buffer_size < sizeof(float))
			return -3;	// Output buffer is too small

		if (!acl::is_aligned_to(output_buffer, alignof(float)))
			return -4;	// Output buffer isn't aligned properly

		const uint32_t num_tracks = compressed_tracks->get_num_tracks();
		if (static_cast<uint32_t>(track_index) >= num_tracks)
			return -5;	// Invalid transform index

		acl::decompression_context<scalar_decompression_settings> context;
		if (!context.initialize(*compressed_tracks))
			return -6;	// Failed to initialize our context

		const acl::sample_rounding_policy rounding_policy_ = static_cast<acl::sample_rounding_policy>(rounding_policy);
		context.seek(sample_time, rounding_policy_);

		float* output_buffer_ = reinterpret_cast<float*>(output_buffer);
		single_scalar_track_writer track_writer(output_buffer_);
		context.decompress_track(track_index, track_writer);

		return 0;
	}
	else
	{
		// An unsupported track type
		return -10;
	}
}
