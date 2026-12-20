#!/bin/sh
# Core-purity gate.
#
# The bus, CPU and machine core must stay independent of host files, printing,
# randomness and wall time (AGENTS.md). This script scans caller-supplied
# source paths for forbidden host calls and is the single source of the
# predicate, so the gate and its self-test cannot drift apart.
#
# Exit codes:
#   0  every path is clean
#   1  a path is unreadable, or the first forbidden host call was found
#   2  no arguments (usage)
set -eu

if [ "$#" -eq 0 ]; then
    printf '%s\n' "Usage: $0 <source-file> [source-file ...]" >&2
    exit 2
fi

for path in "$@"; do
    if [ ! -r "$path" ]; then
        printf '%s\n' "FAIL: core-purity gate cannot read $path" >&2
        exit 1
    fi
done

# A non-word character (or line start) before the name and an optional
# whitespace run before "(" keep names such as mb_bus_write8 from matching.
# Member-access prefixes (. and ->) are excluded too, so a device callback such
# as d->read(...) or d->write(...) is not mistaken for POSIX read(2)/write(2).
# The families are printing/formatting, host file I/O (stdio stream and
# positioning calls, and POSIX open/close/read/write/lseek/stat, directory
# iteration, mmap/munmap and dlopen), wall time, randomness, environment,
# process control and termination. src/save.c owns host file I/O and is never
# scanned.
pattern='(^|[^[:alnum:]_.>-])(printf|fprintf|vfprintf|sprintf|snprintf|vprintf|puts|fputs|putchar|fputc|perror|fopen|fread|fwrite|fclose|fseek|ftell|rewind|remove|rename|tmpfile|fgets|fgetc|getc|getchar|ungetc|feof|ferror|clearerr|setvbuf|fflush|open|close|read|write|lseek|stat|opendir|readdir|closedir|mmap|munmap|dlopen|time|clock|clock_gettime|gettimeofday|rand|srand|getenv|system|popen|exit|abort)[[:space:]]*\('

for path in "$@"; do
    if matches=$(grep -nE "$pattern" "$path"); then
        printf '%s\n' \
            "FAIL: core-purity gate found a forbidden host call in $path:" >&2
        printf '%s\n' "$matches" >&2
        exit 1
    fi
done

printf '%s\n' "PASS: core-purity gate found no host calls in $# source file(s)"
