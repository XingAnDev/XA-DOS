#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

CLANG="${CLANG:-clang}"
OUT="${1:-build/host-tests}"
mkdir -p "$OUT"
FLAGS=(-std=c11 -O1 -g -Wall -Wextra -Werror
       -fsanitize=address,undefined -fno-omit-frame-pointer -I include)

run_test() {
    local name="$1"
    shift
    printf '\n[ BUILD ] %s\n' "$name"
    "$CLANG" "${FLAGS[@]}" "$@" -o "$OUT/$name"
    printf '[ TEST  ] %s\n' "$name"
    ASAN_OPTIONS=detect_leaks=1 "$OUT/$name"
}

run_test ramfs_path_test \
    kernel/fs/ramfs.c tests/host/ramfs_path_test.c
run_test hwinfo_host_test \
    kernel/hardware/hwinfo.c tests/host/hwinfo_host_test.c
run_test keyboard_page_keys_test \
    kernel/drivers/keyboard.c tests/host/keyboard_page_keys_test.c
run_test tui_navigation_test \
    kernel/shell/tui.c kernel/shell/command_catalog.c tests/host/tui_navigation_test.c
run_test tui_framebuffer_test \
    kernel/terminal.c kernel/shell/tui.c kernel/shell/command_catalog.c tests/host/tui_framebuffer_test.c
run_test command_catalog_test \
    kernel/shell/command_catalog.c tests/host/command_catalog_test.c
run_test terminal_scrollback_test \
    kernel/terminal.c tests/host/terminal_scrollback_test.c
run_test net_packet_test \
    kernel/net/packet.c tests/host/net_packet_test.c
run_test net_state_test \
    kernel/net/state.c tests/host/net_state_test.c
run_test block_partition_test \
    kernel/storage/block.c kernel/storage/partition.c tests/host/block_partition_test.c
run_test partition_edit_test \
    kernel/storage/block.c kernel/storage/partition.c kernel/storage/partition_edit.c tests/host/partition_edit_test.c
run_test ata_identify_test \
    kernel/storage/ata_identify.c tests/host/ata_identify_test.c
run_test ata_pio_mock_test \
    kernel/storage/ata_identify.c kernel/storage/ata_pio.c kernel/storage/block.c tests/host/ata_pio_mock_test.c
run_test ahci_spec_test \
    kernel/storage/ahci_spec.c tests/host/ahci_spec_test.c
run_test pci_scan_test \
    kernel/hardware/pci_scan.c tests/host/pci_scan_test.c
run_test firmware_parse_test \
    kernel/hardware/firmware.c tests/host/firmware_parse_test.c
run_test pfs_test \
    kernel/fs/pfs.c kernel/storage/block.c kernel/storage/partition.c tests/host/pfs_test.c
run_test dhcp_host_test \
    kernel/net/dhcp.c tests/host/dhcp_host_test.c
run_test dns_host_test \
    kernel/net/dns.c tests/host/dns_host_test.c
run_test net_loopback_test \
    kernel/net/stack.c kernel/net/state.c kernel/net/packet.c tests/host/net_loopback_test.c
run_test network_command_test \
    kernel/shell/network_command.c kernel/net/state.c tests/host/network_command_test.c
run_test rtl8139_status_test \
    tests/host/rtl8139_status_test.c
run_test e1000_status_test \
    tests/host/e1000_status_test.c
run_test sha256_test \
    kernel/crypto/sha256.c tests/host/sha256_test.c
run_test http_response_test \
    kernel/net/http.c tests/host/http_response_test.c
run_test http_download_test \
    kernel/net/http_client.c kernel/net/http.c kernel/crypto/sha256.c tests/host/http_download_test.c
run_test tcp_client_test \
    kernel/net/stack.c kernel/net/packet.c kernel/net/state.c tests/host/tcp_client_test.c
run_test xae_vm_test \
    kernel/exec/xae_vm.c tests/host/xae_vm_test.c

python3 tools/xaecc.py programs/PACMAN.XAS build/PACMAN.XAE
run_test pacman_vm_test \
    kernel/exec/xae_vm.c tests/host/pacman_vm_test.c

python3 tests/host/xaecc_test.py

printf '\nAll 29 ASan/UBSan host test groups passed, plus 4 XAS assembler tests.\n'
