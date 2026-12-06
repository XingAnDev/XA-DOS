# XA-PAC — XAS v2 maze game

XA-PAC is the first integrated interactive XAS application. Its game logic is written in `programs/PACMAN.XAS`, assembled by `tools/xaecc.py` into XAE v2, and executed by the in-kernel XA-VM.

## Game features

- 17 x 9 character maze, stored in the XAE data segment and copied into private VM memory.
- Keyboard movement with WASD or arrow keys.
- Wall collision and pellet collection.
- Score, remaining dots, and three lives.
- One chasing ghost and one horizontal patrol ghost.
- Collision handling, life reset, win condition, game-over screen, and Escape exit.
- Terminal rendering uses bounded `CLS`, `LOCATE`, `PUTCHAR`, `COLOR`, and `PRINT` VM host services.
- The frame loop uses `YIELD 80`; the game runs synchronously and does not require a process scheduler.

## Build

The Windows PowerShell build automatically compiles the game before compiling the kernel:

```powershell
python .\tools\xaecc.py .\programs\PACMAN.XAS .\build\PACMAN.XAE
python .\tools\xae2inc.py .\build\PACMAN.XAE .\build\pacman.inc --force
.\build.ps1
```

`build.ps1` performs the XAS assembly and include conversion automatically. Python 3 is therefore a required build tool in dev11.

## Install to persistent XAPFS

1. Boot XA-DOS and use a disposable IDE ATA PIO disk with a valid MBR partition.
2. Probe the ATA disk first and verify that FLUSH CACHE is reported as supported. Initialize/partition/format a disposable test partition as XAPFS using the existing `FDISK`, `DISK ARM-WRITE`, and `PFS FORMAT` flow.
3. Mount the volume writable:

   ```text
   DISK PROBE
   DISK INFO 0
   DISK ARM-WRITE 0 CONFIRM-WRITES
   PFS MOUNT 0 0
   ```

4. Install the game. It shows a replacement preview and requires Y confirmation:

   ```text
   PFS INSTALL PACMAN
   ```

5. Run the persistent copy:

   ```text
   RUN PACMAN.XAE
   ```

   or simply:

   ```text
   PACMAN
   ```

`RUN` checks the currently mounted XAPFS volume first. The built-in image is used as an installation payload only; the game is not placed in XARFS on every boot. After a reboot, probe and mount the same XAPFS volume before running the game. A read-only mount is sufficient to execute an already installed game.

## Controls

- Arrow keys or `W`, `A`, `S`, `D`: move.
- `Esc`: exit the game and return to XA-DOS.

## Resource and safety boundaries

The XAE v2 image is about 2.2 KiB at this snapshot and declares 512 bytes of private VM memory. The VM caps memory at 8192 bytes, uses a fixed 64-entry call stack, bounds-checks memory reads/writes, and limits each non-yielding execution slice to 100,000 instructions. `YIELD` is a timer wait and instruction-budget checkpoint, not a multitasking scheduler.

The game's source and execution path have host-side ASan/UBSan integration coverage using a simulated keyboard and terminal. This does not replace VMware or real keyboard/framebuffer testing. Persistent install and cold-boot loading require a disposable IDE VMDK and must be verified on the target VM.
