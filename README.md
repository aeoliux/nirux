# Nirux
Experimental UNIX-like monolithic kernel aimed to support legacy devices (atm).

## Abilities
- Multiboot loader standard.
- Semi-modular architecture - each type of hardware is handler by interfaces which are defined properly - check `interface_template.c`.
  - each interface claims major device nodes (0 to 255, ex. 8 - block layer byte access, 9 - block layer sector/block access, 20 - raw usb nodes).
  - each interface manages its minor nodes (0 to 255) by themselves.
  - access to each device node can be restricted to specific UID, GID and to specific POSIX access mode.
  - each interface provides its own API for device-specific drivers.
  - interface is supposed to provide:
    - `init` - function initialising interface (ex. allocate needed memory, prepare data, claim node, restrict node).
    - `read` - read from device node. Used by `dread` syscall that looks for interface assigned to provided major node and then executes this function.
    - `write` - write to device node. Used by `dwrite`.
    - `ioctl` - control device node parameters and states. Used by `dioctl`.
    - `modctl` - used by kernel and device drivers to communicate with interface.
      - Main purpose is to notice interface about detected hardware that corresponds to that interface. Interface should then allocate minor node for that device.
      - Should at least provide device node name construction (opcode `0xf0000000`, where bits 0-7 is major node and 8-15 is minor node).
  - `dinfo` iterates over each device node and returns specific information including node name provided by `modctl`.
  - purpose of this architecture is to provide abstraction layer, so it is simple to implement support for new type of hardware and API for userspace to easily interact with each hardware in a standardised way.
  - currently implemented interfaces:
    - `block` - handling mass storage block devices (ex. hard drives, optical disks, floppy disks, usb flash drives). `block` interface handles detection of partitions manually and allocates proper nodes for detected volumes.
    - `input` - provides device nodes for keyboards, mouses and auxiliary devices - currently uses PS/2-specific protocol.
    - `pseudo` - virtual nodes such as stdin, stdout, zero, null, etc.
    - `term` - implements generic layer for terminal buffer devices including virtual terminals (TTYs) - kernel's hard dependency (the only text display engine).
    - `video` - exposes video nodes for framebuffers - requires each driver to handle text and pixel buffer modes by themselves. If driver supports pixel buffer mode, `video` interface can ask the driver to perform the switch. This interface exposes different data in device node based on framebuffer state - text or linear pixels. Virtual terminal has hard dependency on `video`.
    - `usb` - handles usb devices and controllers (atm only `control` submission is implemented, is buggy if more than 1 usb device is connected, can crash the whole machine - be careful).
- Basic handling of stdin and stdout.
- Preemptive multitasking triggered by hardware timer with PIDs, SIDs, PGIDs and basic signaling (atm no custom signals and this feature is experimental due to possible bugs of the stack).
- Execution of userspace binaries with proper memory access (supported custom SSB format). SSB binary can be uploaded as multiboot module to be executed instead of mounting filesystem.
- Filesystem layer - currently read-only with proper mountpointing and path tracing.
- Supported filesystems:
  - Read-only access to FAT12, FAT16 and FAT32 volumes.
  - `devfs` - provides restricted access to device nodes over filesystem layer.
  - **Planned** implementing custom filesystem inspired by FAT which includes support for UNIX permissions and entry types.

## Hardware supported
- CPU architectures: `i386` (maybe), `i486`, `i586`, `i686` compatible.
- PCI devices detection and proper memory mapping.
- CardBus 32-bit PCCards detection on Yenta-compatible controllers (tested on Toshiba Satellite Pro 470CDT, hotplug unsupported - card must be inserted before PCI bus initialisation, 16-bit PCMCIA unsupported).
- Storage (device only up to 4GB, due to wrong implementation using 32-bit seek - to be changed into 64-bit):
  - Read and write from/into IDE LBA28 disk drives. DMA is supported for PCI DMA-capable controllers, if the drive already has DMA enabled (PCI native mode unsupported atm - IRQ unimplemented). (PATA tested, SATA untested).
  - Reading floppy disks using ISA-compatible PC controller (both legacy AT controller and newer 0x90 revision).
- Video:
  - Standard PC VGA text buffer.
- Input:
  - PS/2 mouse (only packet capture) and keyboard (fully functional input in virtual terminal).
- USB (WIP - currently only device enumeration with `control` packet):
  - OHCI controller.
