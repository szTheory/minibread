# Phase 8 sound, input and saves record

Counts-only LOCAL evidence for the primary retail title session. This record
carries no title, path, filename, image hash or BIOS hash; the opaque img-NN
ID comes from the private nomination map. The evidence class is LOCAL: the run
uses the owner-supplied stock BIOS and retail cartridge through the local
runner, not an integrated frontend.

The field names below are the exact names tools/phase8-av-trace.sh prints. Plan
08-07 replaces each NOT RUN value after the 4,320-frame local trace; the
record-check accepts this template unchanged.

evidence_class: LOCAL
primary: img-02
frames: 4320
predicate_profile: phase8-v1
status: NOT RUN

## Audio summary

audio_active_windows: NOT RUN
audio_audible_windows: NOT RUN
audio_distinct_zcr: NOT RUN
audio_clip_permille_max: NOT RUN
audio_first_audible_frame: NOT RUN

## Input counters

input_events: NOT RUN
input_events_delivered: NOT RUN
input_polls: NOT RUN
input_first_event_frame: NOT RUN
input_first_applied_frame: NOT RUN

## EEPROM save evidence

eeprom_before_crc32: NOT RUN
eeprom_after_crc32: NOT RUN
eeprom_changed: NOT RUN
eeprom_writes: NOT RUN
eeprom_reads: NOT RUN
eeprom_first_write_addr: NOT RUN
eeprom_last_write_addr: NOT RUN
fresh_process_loaded: NOT RUN
fresh_process_reads: NOT RUN
fresh_process_writes: NOT RUN
fresh_process_before_crc32: NOT RUN
fresh_process_after_crc32: NOT RUN

## RTC counters

rtc_seconds: NOT RUN
rtc_ctrl_last: NOT RUN
rtc_writes: NOT RUN
rtc_reads: NOT RUN

## PTM counts

ptm_unit0_writes: NOT RUN
ptm_unit1_writes: NOT RUN
ptm_unit2_writes: NOT RUN
ptm_underflow_raises: NOT RUN
ptm_compare_raises: NOT RUN
