/*
 * Link-only probe for the installed static archive.
 *
 * Every public symbol a consumer can see in include/minibread/ must resolve
 * when the consumer links libminibread.a. This probe references the report
 * and save families, which were declared by installed headers but absent from
 * the archive (CR-02). It is compiled and linked, not run, so no host state is
 * touched. The volatile function pointers keep the references from being
 * folded away by the compiler.
 */

#include <stddef.h>
#include <stdint.h>

#include "minibread/report.h"
#include "minibread/save.h"

static const char *(*volatile report_reason_name)(mb_stop_reason);
static const char *(*volatile report_status_name)(const mb_machine *);
static void (*volatile report_human)(const mb_machine *, FILE *);
static void (*volatile report_json)(const mb_machine *, FILE *);
static mb_save_result (*volatile save_load)(const char *, uint8_t *, size_t,
                                             size_t *);
static mb_save_result (*volatile save_store)(const char *, const uint8_t *,
                                              size_t);
static const char *(*volatile save_result_name)(mb_save_result);
static uint32_t (*volatile crc32_fn)(const uint8_t *, size_t);

int main(void)
{
    report_reason_name = mb_report_reason_name;
    report_status_name = mb_report_status_name;
    report_human = mb_report_human;
    report_json = mb_report_json;
    save_load = mb_save_load;
    save_store = mb_save_store;
    save_result_name = mb_save_result_name;
    crc32_fn = mb_crc32;

    return report_reason_name == NULL || report_status_name == NULL ||
           report_human == NULL || report_json == NULL ||
           save_load == NULL || save_store == NULL ||
           save_result_name == NULL || crc32_fn == NULL;
}
