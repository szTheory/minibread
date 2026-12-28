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
status: pass

## Audio summary

audio_active_windows: 30
audio_audible_windows: 29
audio_distinct_zcr: 27
audio_clip_permille_max: 0
audio_first_audible_frame: 0

## Input counters

input_events: 22
input_events_delivered: 22
input_polls: 19649
input_first_event_frame: 240
input_first_applied_frame: 240

## EEPROM save evidence

eeprom_before_crc32: null
eeprom_after_crc32: 698656626
eeprom_changed: null
eeprom_writes: 918
eeprom_reads: 834
eeprom_first_write_addr: 0
eeprom_last_write_addr: 163
fresh_process_loaded: true
fresh_process_reads: 298
fresh_process_writes: 0
fresh_process_before_crc32: 698656626
fresh_process_after_crc32: 698656626

## RTC counters

rtc_seconds: 59
rtc_ctrl_last: 3
rtc_writes: 2
rtc_reads: 46

## PTM counts

ptm_unit0_writes: 33
ptm_unit1_writes: 12
ptm_unit2_writes: 2999
ptm_underflow_raises: 19070
ptm_compare_raises: 19499

## Notes

Run on 2026-12-28 with the verified gameplay route and a blank save, so
eeprom_before_crc32 and eeprom_changed are null: there was no earlier save to
compare. The second process loaded the written save with the same CRC32 and
wrote nothing. The build used CFLAGS=-O2; the default unoptimized build ran
past the 60-second limit on a loaded host and was reported as unknown.

The owner listened to audio byte-identical to this run and reported
recognizable game sound effects, a little crunchy. Cleanup is deferred.
A route without the final press does not win the race.
