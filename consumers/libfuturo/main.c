/* Installed-consumer proof for libfuturo's synthetic-v1 profile.
 *
 * Mirrors libfuturo's official examples/synthetic/main.c in a compact form:
 * query the profile, create an instance, then for each row set input, advance
 * one work unit into a 2x2 Gray8 video buffer and a mono S16 audio buffer,
 * copy the four-byte media span, and destroy the instance. Every status and
 * metadata check must match before the single PASS line is printed.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfuturo/libfuturo.h>

static const char *status_name(lf_status status) {
    switch (status) {
    case LF_OK: return "LF_OK";
    case LF_INVALID_ARGUMENT: return "LF_INVALID_ARGUMENT";
    case LF_UNSUPPORTED: return "LF_UNSUPPORTED";
    case LF_LIMIT_EXCEEDED: return "LF_LIMIT_EXCEEDED";
    case LF_BUFFER_TOO_SMALL: return "LF_BUFFER_TOO_SMALL";
    case LF_RESOURCE_EXHAUSTED: return "LF_RESOURCE_EXHAUSTED";
    }
    return "unknown status";
}

static int require_status(const char *operation, lf_status status) {
    if (status == LF_OK) {
        return 1;
    }
    fprintf(stderr, "FAIL: %s returned %s (%d)\n", operation,
            status_name(status), (int)status);
    return 0;
}

int main(void) {
    static const uint32_t inputs[2] = {0u, 1u};
    const size_t row_count = sizeof(inputs) / sizeof(inputs[0]);
    lf_profile profile = {.struct_size = sizeof(profile)};
    lf_instance *instance = NULL;
    int exit_code = 1;
    size_t row;
    lf_status status;

    status = lf_get_profile("synthetic-v1", NULL, &profile);
    if (!require_status("lf_get_profile(synthetic-v1)", status)) {
        goto cleanup;
    }
    if (profile.profile_id == NULL || profile.core_id == NULL ||
        strcmp(profile.profile_id, "synthetic-v1") != 0 ||
        strcmp(profile.core_id, "synthetic") != 0 ||
        profile.api_revision != 1u) {
        fprintf(stderr, "FAIL: synthetic-v1 profile identity mismatch\n");
        goto cleanup;
    }
    if (profile.video_format != LF_VIDEO_GRAY8 ||
        profile.video_width != 2u || profile.video_height != 2u ||
        profile.video_bytes_per_pixel != 1u ||
        profile.audio_encoding != LF_AUDIO_S16_NATIVE ||
        profile.audio_layout != LF_AUDIO_INTERLEAVED ||
        profile.audio_channels != 1u ||
        profile.media_extent_bytes != 4u) {
        fprintf(stderr, "FAIL: synthetic-v1 profile format mismatch\n");
        goto cleanup;
    }

    status = lf_create("synthetic-v1", NULL, &instance);
    if (!require_status("lf_create(synthetic-v1)", status)) {
        goto cleanup;
    }
    if (instance == NULL) {
        fprintf(stderr, "FAIL: lf_create returned a NULL instance\n");
        goto cleanup;
    }

    for (row = 0u; row < row_count; ++row) {
        uint8_t video[4];
        int16_t audio[4];
        uint8_t media[4];
        lf_input input = {
            .struct_size = sizeof(input),
            .buttons = inputs[row],
        };
        lf_run_request request = {
            .struct_size = sizeof(request),
            .work_units = 1u,
            .video_data = video,
            .video_capacity_bytes = sizeof(video),
            .video_stride_bytes = 2u,
            .audio_data = audio,
            .audio_capacity_samples = sizeof(audio) / sizeof(audio[0]),
        };
        lf_run_result result = {.struct_size = sizeof(result)};
        lf_media_info media_info = {.struct_size = sizeof(media_info)};

        memset(video, 0xA5, sizeof(video));
        audio[0] = INT16_C(1234);
        audio[1] = INT16_C(1234);
        audio[2] = INT16_C(1234);
        audio[3] = INT16_C(1234);
        memset(media, 0xA5, sizeof(media));

        status = lf_set_input(instance, &input);
        if (!require_status("lf_set_input", status)) {
            goto cleanup;
        }
        status = lf_advance(instance, &request, &result);
        if (!require_status("lf_advance", status)) {
            goto cleanup;
        }
        status = lf_copy_media(instance, media, sizeof(media), &media_info);
        if (!require_status("lf_copy_media", status)) {
            goto cleanup;
        }

        if (result.requested_units != 1u || result.actual_units != 1u ||
            result.overshoot_units != 0u ||
            result.sampled_buttons != inputs[row] ||
            result.video_valid != 1u || result.audio_valid != 1u ||
            result.cumulative_units != (uint64_t)(row + 1u) ||
            result.time_unit != LF_TIME_SYNTHETIC_STEP ||
            result.stop_reason != LF_STOP_BUDGET_REACHED ||
            result.video_format != LF_VIDEO_GRAY8 ||
            result.video_width != 2u || result.video_height != 2u ||
            result.video_stride_bytes != 2u ||
            result.video_extent_bytes != 4u ||
            result.audio_encoding != LF_AUDIO_S16_NATIVE ||
            result.audio_layout != LF_AUDIO_INTERLEAVED ||
            result.audio_channels != 1u ||
            result.audio_produced_samples != 2u ||
            media_info.identity == NULL ||
            strcmp(media_info.identity, "synthetic-media-v1") != 0 ||
            media_info.extent_bytes != 4u ||
            media_info.guest_generation != (uint64_t)(row + 1u)) {
            fprintf(stderr, "FAIL: row %lu metadata mismatch\n",
                    (unsigned long)(row + 1u));
            goto cleanup;
        }
    }

    exit_code = 0;

cleanup:
    status = lf_destroy(&instance);
    if (status != LF_OK) {
        fprintf(stderr, "FAIL: lf_destroy returned %s (%d)\n",
                status_name(status), (int)status);
        exit_code = 1;
    }
    if (exit_code == 0) {
        printf("PASS: installed libfuturo consumer ran synthetic-v1 "
               "(%lu rows, media synthetic-media-v1)\n",
               (unsigned long)row_count);
    }
    return exit_code;
}
