#!/bin/sh
# profile.sh - record a GENERIC machine/VM profile label for a measurement run.
#
# Every number in this repo ships labelled with the profile that produced it
# (see CLAUDE.md, "Measurement discipline"). This script prints that label.
# It never prints a CPU model, a hostname, an account name, a kernel build
# number, or any other host-identifying value (see CLAUDE.md, "Public-repo
# host-id scrub rule") - only the generic shape of the host: a core/thread
# class, the governor, pinning, isolation, and bare-metal vs VM.
#
# Runs unchanged on the host or inside a lowlat-* lab guest (Ch10). CRITICAL:
# a lowlat guest boots with --cpu host-passthrough, so /proc/cpuinfo inside
# the guest exposes the REAL host CPU model. This script never reads a CPU
# model string at all, host or guest, and when it detects it is running in a
# KVM guest it reports only a vCPU count class ("N-vCPU KVM guest"), never a
# core/thread/chassis breakdown that could hint at the underlying hardware.
#
# Usage: scripts/profile.sh [label] [pinning]
#   label     optional free-text tag for this run (e.g. "ch01-baseline").
#             Do not put a hostname or account name in it; nothing here
#             checks that for you.
#   pinning   optional pinning description applied by the calling lane (e.g.
#             a demo.sh lane that pins the measured binary, not this script,
#             to a CPU). Overrides this script's own self-affinity guess.
#             Same value may be supplied via the PINNING env var.
#
# Output: one KEY=value pair per line, suitable for `. `-sourcing or for
# `grep` by a results-writer script.

set -eu

run_label="${1:-unlabeled}"
pinning_override="${2:-${PINNING:-}}"

# --- logical CPU count ------------------------------------------------
logical="unknown"
if command -v getconf >/dev/null 2>&1; then
  logical=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo unknown)
fi
if [ "$logical" = "unknown" ] && command -v nproc >/dev/null 2>&1; then
  logical=$(nproc 2>/dev/null || echo unknown)
fi

# --- physical core count (Linux /proc/cpuinfo only) --------------------
physical="unknown"
if [ -r /proc/cpuinfo ]; then
  physical=$(awk '
    /^physical id/ { pid = $NF }
    /^core id/     { print pid "-" $NF }
  ' /proc/cpuinfo | sort -u | wc -l | tr -d ' ')
  [ "$physical" -eq 0 ] 2>/dev/null && physical="unknown"
fi

# --- chassis class: generic laptop/desktop/server, never the model -----
chassis="unknown"
if [ -r /sys/class/dmi/id/chassis_type ]; then
  chassis_type=$(cat /sys/class/dmi/id/chassis_type 2>/dev/null || echo "")
  case "$chassis_type" in
    8 | 9 | 10 | 14) chassis="laptop" ;;
    3 | 4 | 6 | 7) chassis="desktop" ;;
    17 | 23 | 28) chassis="server" ;;
    *) chassis="unknown" ;;
  esac
fi

# --- CPU governor --------------------------------------------------------
governor="unknown"
if [ -r /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor ]; then
  governor=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)
fi

# --- isolation: parsed from /proc/cmdline, not /sys/devices/system/cpu/
# isolated. The sysfs file only ever reflects isolcpus=; this chapter also
# cares about nohz_full= and rcu_nocbs=, and cmdline is the one place all
# three are visible, identically on the host or inside a lowlat guest. -----
isolation="none"
if [ -r /proc/cmdline ]; then
  cmdline_content=$(cat /proc/cmdline 2>/dev/null || echo "")
  iso_parts=""
  for tok in $cmdline_content; do
    case "$tok" in
      isolcpus=* | nohz_full=* | rcu_nocbs=*)
        if [ -z "$iso_parts" ]; then
          iso_parts="$tok"
        else
          iso_parts="${iso_parts},${tok}"
        fi
        ;;
      *) ;;
    esac
  done
  [ -n "$iso_parts" ] && isolation="$iso_parts"
fi

# --- pinning: an explicit override (arg/env) takes priority, since the
# lane that actually pins the measured binary is usually a different
# process than this script. Otherwise fall back to this process's own CPU
# affinity, parsed from /proc/self/status so no extra tool is needed. -----
pinning="none"
if [ -n "$pinning_override" ]; then
  pinning="$pinning_override"
elif [ -r /proc/self/status ] && [ "$logical" != "unknown" ]; then
  allowed_list=$(awk -F: '/^Cpus_allowed_list:/ { gsub(/\t/, "", $2); print $2 }' /proc/self/status)
  if [ -n "$allowed_list" ]; then
    allowed_count=0
    old_ifs=$IFS
    IFS=,
    for tok in $allowed_list; do
      case "$tok" in
        *-*)
          range_start=${tok%-*}
          range_end=${tok#*-}
          allowed_count=$((allowed_count + range_end - range_start + 1))
          ;;
        *)
          allowed_count=$((allowed_count + 1))
          ;;
      esac
    done
    IFS=$old_ifs
    if [ "$allowed_count" -lt "$logical" ] 2>/dev/null; then
      pinning="pinned(${allowed_count}/${logical})"
    fi
  fi
fi

# --- bare metal vs VM -------------------------------------------------------
# A lowlat-* guest reports "kvm" (or "qemu" under TCG) here; label it
# explicitly as a KVM guest rather than the generic "vm:$detected_virt" shape
# so a results header can tell at a glance this number is VM-shaped (see
# CLAUDE.md, "Measurement discipline" and r06's in-guest cyclictest framing).
virt="bare-metal"
is_kvm_guest=0
if command -v systemd-detect-virt >/dev/null 2>&1; then
  detected_virt=$(systemd-detect-virt 2>/dev/null) || detected_virt="none"
  case "$detected_virt" in
    kvm | qemu)
      virt="kvm-guest"
      is_kvm_guest=1
      ;;
    none) : ;;
    *) virt="vm:$detected_virt" ;;
  esac
elif [ -r /proc/cpuinfo ] && grep -q '^flags.*hypervisor' /proc/cpuinfo 2>/dev/null; then
  virt="vm:unknown"
fi

# --- kernel major.minor only (never the full build string) ---------------
kernel="unknown"
if command -v uname >/dev/null 2>&1; then
  kernel=$(uname -r | cut -d. -f1,2)
fi

# --- realtime kernel flag: PREEMPT_RT vs a stock kernel, never the full
# `uname -v` build string (see CLAUDE.md, "Public-repo host-id scrub rule").
kernel_rt="unknown"
if command -v uname >/dev/null 2>&1; then
  uname_v=$(uname -v 2>/dev/null || echo "")
  case "$uname_v" in
    *PREEMPT_RT*) kernel_rt="yes" ;;
    *)
      full_kernel=$(uname -r 2>/dev/null || echo "")
      config_file="/boot/config-${full_kernel}"
      if [ -n "$full_kernel" ] && [ -r "$config_file" ]; then
        if grep -q '^CONFIG_PREEMPT_RT=y' "$config_file" 2>/dev/null; then
          kernel_rt="yes"
        else
          kernel_rt="no"
        fi
      fi
      ;;
  esac
fi

# --- CPU class: a lowlat guest boots --cpu host-passthrough, so /proc/cpuinfo
# exposes the REAL host CPU model inside the guest. Report only a vCPU count
# there -- never the physical/chassis breakdown below, which is meaningless
# for a guest anyway and invites reading the host's shape through it. -------
if [ "$is_kvm_guest" -eq 1 ]; then
  cpu_class="${logical}-vCPU KVM guest"
else
  cpu_class="${physical}-core/${logical}-thread"
  if [ "$chassis" != "unknown" ]; then
    cpu_class="${cpu_class} ${chassis} CPU"
  else
    cpu_class="${cpu_class} CPU"
  fi
fi

printf 'profile_label=%s\n' "$run_label"
printf 'cpu_class=%s\n' "$cpu_class"
printf 'governor=%s\n' "$governor"
printf 'pinning=%s\n' "$pinning"
printf 'isolation=%s\n' "$isolation"
printf 'virt=%s\n' "$virt"
printf 'kernel=%s\n' "$kernel"
printf 'kernel_rt=%s\n' "$kernel_rt"
