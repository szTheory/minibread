/* Smallest reproducer for the MiniBread-profile contract gap.
 *
 * libfuturo 0.4.0 profiles are a static compile-time table. There is no
 * consumer-side registration, plugin, vtable or session API, so a request for
 * a MiniBread profile id is refused by the ordinary unknown-id path. This
 * program records the exact call, status and source citation; it does not
 * claim an upstream fix or that MiniBread is a libfuturo profile.
 */
#include <stdio.h>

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

int main(void) {
    lf_profile profile = {.struct_size = sizeof(profile)};
    const lf_status status =
        lf_get_profile("minibread-preview-v1", NULL, &profile);

    printf("CALL: lf_get_profile(\"minibread-preview-v1\", NULL, &profile)\n");
    printf("STATUS: %s (%d)\n", status_name(status), (int)status);
    printf("SOURCE: src/synthetic.c:1009 static const lf_profile_descriptor "
           "k_profile_descriptors[]\n");
    printf("SOURCE: src/synthetic.c:1185-1199 find_profile_descriptor returns "
           "NULL for an unknown id\n");
    printf("SOURCE: src/synthetic.c:1201-1213 lf_get_profile maps a NULL "
           "descriptor to LF_INVALID_ARGUMENT\n");
    printf("GAP: MiniBread is not a libfuturo profile and libfuturo has no "
           "consumer-side registration API.\n");

    if (status != LF_INVALID_ARGUMENT) {
        fprintf(stderr,
                "FAIL: expected LF_INVALID_ARGUMENT (1) for "
                "minibread-preview-v1, got %s (%d)\n",
                status_name(status), (int)status);
        return 1;
    }

    printf("PASS: minibread-preview-v1 is refused with LF_INVALID_ARGUMENT\n");
    return 0;
}
