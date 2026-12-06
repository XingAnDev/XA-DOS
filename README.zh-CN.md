# XA-DOS

**一个独立、实验性的 x86-64 命令行操作系统。**
XA-DOS 1.0.0-dev11-hotfix2 新增有界的 256 行终端历史缓冲区，可在普通 Shell 提示符下使用 PgUp/PgDn 浏览；报告专用分页器保持原有行为。同时，当没有挂载可写 XAPFS 卷时，`PFS INSTALL PACMAN` 会在预览和确认之前直接拒绝，并区分磁盘尚未探测与设备未报告 ATA FLUSH CACHE 支持。

[English README](README.md)

> **当前开发快照：1.0.0-dev11-hotfix2（实验性预发行版，非稳定版）。**本项目用于操作系统开发学习、源码研究和虚拟机实验，不适用于生产环境、安全关键设备或真实航天器。

XA-DOS 是独立内核项目，不是 Linux 发行版。它使用 Limine 启动协议，主要使用 freestanding C 编写，目标平台为 x86-64，并提供自己的文本终端、命令解释器、易失性文件系统、基础内存管理器和字节码运行时。

---

## 目录

- [项目状态](#项目状态)
- [1.0.0-dev11 功能](#100-dev11-功能)
- [系统架构](#系统架构)
- [源码目录](#源码目录)
- [Windows 构建](#windows-1011-构建)
- [VMware 启动](#vmware-workstation-启动)
- [Shell 命令参考](#shell-命令参考)
- [XARFS 文件系统](#xarfs-文件系统)
- [XAS v2 与 XA-PAC](#xas-v2-与-xa-pac)
- [内核接口](#内核接口)
- [测试与验证](#测试与验证)
- [已知限制](#已知限制)
- [项目文档](#项目文档)
- [参与贡献](#参与贡献)
- [许可证](#许可证)

## 项目状态

XA-DOS 1.0.0-dev11-hotfix2 是实验性开发快照，并非稳定版。此版本升级 XAS v2 / XAE v2，增加带边界检查的虚拟机私有内存和受限内核服务，并集成完全使用 `programs/PACMAN.XAS` 编写的键盘迷宫游戏 XA-PAC。Windows 构建会汇编游戏并将已校验的 XAE 文件作为一次性安装载荷加入内核；用户通过 `PFS INSTALL PACMAN` 将其安装到已挂载的可写 XAPFS 卷，再用 `PACMAN` 或 `RUN PACMAN.XAE` 从持久化卷运行。

dev11-hotfix2 构建包含 36 个 freestanding 内核 C 编译单元。在开发容器中使用严格警告完成 `x86_64-unknown-none-elf` 交叉编译，由 LLD 成功链接 ELF64 内核（190,568 字节），没有未解析符号。主机测试结果为 23 组 ASan/UBSan 测试加 4 项 XAS 汇编器测试通过，其中包括终端全局滚动缓冲区测试。这些结果不能证明 Windows ISO 构建、VMware 启动、真实键盘/帧缓冲交互或冷启动持久化安装已通过。

本快照继承早期实验性硬件、存储和网络模块：被动 SMBIOS/ACPI 与 PCI 发现、传统 ATA PIO、MBR 编辑、实验性 XAPFS v1、Intel 82545EM/E1000 和 RTL8139 网卡、IPv4/ICMP、DHCP/DNS、受限同步 TCP 客户端及明文 HTTP 下载。维护者曾报告 dev6-E1000 在 VMware 中成功 DHCP、Ping `8.8.8.8` 和 DNS A 查询；这不能证明 dev11 的 TCP/HTTP 或 XA-PAC 已在 VMware 实测。

**重要：dev11 不是稳定版 1.0.0。** 旧 XAE v1 仍可加载；XAE v2 增加受限私有内存及白名单终端/键盘/时间服务。`YIELD` 是有界定时等待和指令片段检查点，并非抢占式调度器。XAPFS v1 仍为扁平文件系统，不支持目录。内置 PACMAN 镜像只是安装载荷，因为目前没有通用的宿主机到客户机文件导入机制；游戏安装后从 XAPFS 加载，不会在每次启动时复制进易失的 XARFS。

## 1.0.0-dev11 功能

### XAS v2、XAE v2 与 XA-PAC

- XAS v2 汇编器生成 `XAE2` 镜像：36 字节文件头、FNV-1a 校验和、最大 16 KiB 镜像及最大 8 KiB 私有内存。运行时继续兼容 XAE v1。
- 新增整数比较与条件跳转、有界私有内存字节读写、固定 64 项调用栈、非阻塞键盘读取、单调时钟、终端清屏/定位/字符/颜色服务及 `YIELD`。
- VM 检查寄存器、操作数、代码/数据范围、私有内存、调用栈、宿主服务和指令片段预算。来宾字节码不能访问内核指针、端口 I/O、DMA、任意文件、网络套接字或原生机器码。
- 新增 `programs/PACMAN.XAS`：17×9 字符迷宫、WASD/方向键、墙壁碰撞、豆子收集、得分、三条生命、一个追踪幽灵和一个巡逻幽灵、胜利/失败状态及 Esc 退出。
- 普通 Shell 提示符下可用 `PgUp` / `PgDn` 浏览有界的 256 行终端历史；其他按键退出历史视图并继续输入。报告专用分页器仍保留独立分页，`CLS` 会清空历史。
- 使用磁盘编号或解锁写入前必须先执行 `DISK PROBE`。如果设备未探测或 ATA IDENTIFY 未报告 FLUSH CACHE 支持，系统拒绝解锁写入。
- `PFS INSTALL PACMAN` 首先要求已挂载可写 XAPFS 卷，然后才显示预览并要求确认，将 `PACMAN.XAE` 安装到当前已挂载的可写 XAPFS 卷。`PACMAN` 和 `RUN PACMAN.XAE` 优先从持久化 XAPFS 加载。重启后需要重新探测并挂载原卷。
- 游戏逻辑由 XAS 字节码实现；键盘、终端、时间和等待使用受限内核服务。`YIELD` 通过 PIT 定时器等待并重置 VM 指令片段预算，不会调度其他进程。

### 启动、终端与 Shell

- Limine 启动协议、x86-64 ELF 内核、RGB framebuffer 文本终端、PS/2 set-1 轮询键盘、PIT 定时器与 PC 喇叭。
- 命令历史、Tab 补全，以及键盘操作的 `HW`、`PCI`、`FDISK`、磁盘和 PFS 分页视图。`PgUp` / `PgDn` 翻页，`Esc` 返回 Shell。
- `FWINFO` 显示经过边界和校验和检查的 SMBIOS/ACPI 摘要。

### 硬件、存储与网络

- 被动 PCI、SMBIOS、ACPI 发现；传统 ATA PIO LBA28；磁盘默认只读。
- MBR `FDISK`：预览确认后初始化、创建 1 MiB 对齐主分区、删除和修改类型；GPT 与扩展分区保持只读/拒绝编辑。
- 实验性 XAPFS v1 持久化扁平文件系统，支持双元数据表/超级块、写时复制、代数及 CRC32；不支持目录。
- Intel 82545EM/E1000（`8086:100F`）与 RTL8139（`10EC:8139`）是当前仅有的物理网卡后端；启动时网卡保持关闭，需显式执行 `NET START`。
- IPv4/ARP/ICMP、初始 DHCP 租约、DNS A/CNAME、受限同步 TCP 客户端，以及保存到显式挂载可写 XAPFS 卷的明文 HTTP 下载（正文上限 64 KiB）。

### 尚未实现或尚未验证

- 通用并发 Socket、listen/accept、TLS/HTTPS、认证下载、重定向、断点续传、TFTP、IPv6、Wi-Fi 和广泛的新型网卡兼容。
- AHCI、NVMe、SCSI、virtio-blk、USB 大容量存储、FAT32/exFAT/NTFS、XAPFS 目录、日志、加密和自动挂载。
- 用户态隔离、进程调度器、SMP、ACPI 关机和真正的多任务。
- dev11 对应的 Windows PowerShell ISO 构建、VMware 启动、XA-PAC 实际交互运行、持久化安装/冷启动加载及 8 MiB/单核/单线程基线仍需目标环境验证。

## 系统架构

```text
                         Windows 10 / 11 主机
     +-------------------------------------------------------+
     | PowerShell build.ps1                                  |
     |                                                       |
     | Clang --------------------> freestanding C 目标文件   |
     | LLD ----------------------> build/kernel.elf           |
     | Limine 文件 + xorriso ----> build/XA-DOS.iso            |
     | Python 3 xaecc.py --------> 可选 .XAE 程序             |
     +-------------------------------------------------------+
                                      |
                                      v
                         VMware UEFI 虚拟光驱
                                      |
                                      v
                                  Limine
                                      |
                                      v
                           XA-DOS x86-64 内核
       +----------------+----------------+-------------------+
       | Framebuffer    | PS/2 键盘     | PIT / PC Speaker  |
       +----------------+----------------+-------------------+
       | Shell          | XARFS RAM FS   | XAE / XA-VM       |
       +----------------+----------------+-------------------+
       | PMM            | Kernel Heap    | 当前 CR3 的 VMM   |
       +----------------+----------------+-------------------+
```

当前启动流程大致如下：

1. Limine 加载 `boot/kernel.elf`，并提供 framebuffer、内存映射和 HHDM 响应。
2. 内核在早期初始化阶段关闭中断并启动串口日志。
3. 初始化 framebuffer 终端、PS/2 键盘轮询和 PIT 定时器。
4. 根据 Limine usable 内存范围初始化 PMM，并执行 PMM/Heap 自检。
5. 针对当前地址空间执行 VMM 映射自检。
6. 解析并缓存经过地址范围和校验和验证的 SMBIOS/ACPI 摘要。
7. 初始化软件回环网络接口 `lo`；物理网卡保持 DOWN，不发送外部数据包。
8. 初始化 XARFS，并创建 `README.TXT` 和 `SYSTEM/VERSION.TXT`。
9. 初始化 XAE 运行时，将内置的 `HELLO.XAE` 注册到 RAM 文件系统。
10. 播放启动提示音并进入命令解释器。ATA 探测、PFS 挂载和 E1000/RTL8139 启动都必须由用户显式执行。

## 源码目录

```text
XA-DOS/
├── .github/                 GitHub Issue / Pull Request 模板
├── docs/                    架构与子系统文档
│   ├── GITHUB_RELEASE.md
│   ├── HARDWARE_INSPECTOR.md
│   ├── PCI_DISCOVERY.md
│   ├── FIRMWARE.md
│   ├── NETWORKING.md
│   ├── TCP_SOCKET.md
│   ├── HTTP_DOWNLOAD.md
│   ├── INTEL_E1000.md
│   ├── BLOCK_STORAGE.md
│   ├── XAPFS.md
│   ├── KERNEL_API.md
│   ├── MEMORY.md
│   ├── ROADMAP.md
│   ├── TESTING.md
│   ├── XAE.md
│   ├── XARFS.md
│   ├── XAS.md
│   └── XA-PAC.md
├── include/
│   ├── limine_min.h         最小 Limine 请求声明
│   ├── xa.h                 核心、终端、键盘、定时器、蜂鸣器接口
│   ├── xa_hwinfo.h          被动硬件报告 API
│   ├── xa_firmware.h        SMBIOS/ACPI 发现 API
│   ├── xa_pci.h             有界 PCI 设备发现 API
│   ├── xa_rtl8139.h         显式 RTL8139 驱动 API
│   ├── xa_rtl8139_status.h  RTL8139 描述符状态校验帮助函数
│   ├── xa_e1000.h           显式 Intel 82545EM/E1000 驱动 API
│   ├── xa_e1000_status.h    E1000 BAR/描述符校验帮助函数
│   ├── xa_net.h             网络报文解析/构造 API
│   ├── xa_net_state.h       网络接口、路由和 ARP 数据模型
│   ├── xa_net_stack.h       Ethernet/IPv4/ICMP/UDP/TCP 客户端 API
│   ├── xa_http.h            HTTP 响应解析器和下载 API
│   ├── xa_sha256.h          SHA-256 指纹 API
│   ├── xa_dhcp.h / xa_dns.h DHCP 与 DNS 客户端 API
│   ├── xa_block.h / xa_ata.h 块设备/分区与传统 ATA API
│   ├── xa_pfs.h             持久化 XAPFS API
│   ├── xa_exec.h / xa_vm.h XAE v1/v2 运行时与来宾宿主服务 API
│   ├── xa_fs.h              XARFS API
│   └── xa_memory.h          PMM、Heap、VMM API
├── kernel/
│   ├── arch/x86_64/         端口 I/O 与 PCI CF8/CFC 配置空间后端
│   ├── drivers/             PS/2、串口、PC Speaker/PIT、RTL8139、Intel E1000
│   ├── hardware/            CPUID、PCI、SMBIOS 与 ACPI 识别
│   ├── net/                 Ethernet、ARP、IPv4、ICMP、UDP、TCP、DHCP、DNS、HTTP
│   ├── crypto/              SHA-256 实现
│   ├── storage/             ATA PIO、块层、MBR/GPT 与分区切片
│   ├── exec/                XAE v1/v2 解释器和 PACMAN 安装载荷
│   ├── fs/                  XARFS RAM 文件系统与持久化 XAPFS
│   ├── memory/              内存映射、PMM、Heap、VMM
│   ├── shell/               Shell、HW/PCI、磁盘/PFS 与网络命令
│   ├── main.c               Limine 请求和内核初始化
│   └── terminal.c           Framebuffer 终端与位图字体
├── programs/
│   ├── COUNT.XAS            XA-VM 循环示例
│   ├── HELLO.XAS            XAE 兼容性示例
│   └── PACMAN.XAS           XA-PAC 交互迷宫游戏
├── tests/                   硬件、键盘、PCI、网络、存储的主机侧测试
│   └── host/
├── tools/
│   ├── xaecc.py             XAS v2 到 XAE v2 的汇编器（兼容旧式源码）
│   └── xae2inc.py           校验 XAE v1/v2 并生成 C include 的工具
├── build.ps1                Windows PowerShell ISO 构建脚本
├── limine.conf              Limine 启动菜单项
├── linker.ld                x86-64 内核链接脚本
├── LICENSE
├── README.md
└── README.zh-CN.md
```

`build/`、`tools/limine-cache/`、目标文件、ELF、ISO、Python 缓存和生成的 `.XAE` 文件属于构建产物，已通过 `.gitignore` 排除。

## Windows 10/11 构建

当前支持的构建方式是 Windows PowerShell。**构建内核不要求 WSL、Ubuntu、GCC、NASM 或 Linux 虚拟机。** NASM 不参与 XAS/XAE：XAS 由 Python 汇编器转换为 XA-VM 字节码，详见下文。

### 必需工具

| 工具 | 用途 | 说明 |
|---|---|---|
| Windows PowerShell | 执行 `build.ps1` | Windows 10/11 环境；可使用系统 PowerShell 或 PowerShell 7。 |
| Windows 版 LLVM | C 编译和 ELF 链接 | 必须有 `clang.exe` 和 `ld.lld.exe`；脚本会检查 PATH 和 `C:\Program Files\LLVM\bin`。 |
| xorriso | 制作光盘 ISO | 常见做法是通过 MSYS2 安装 `xorriso` 包。 |
| cygpath | 将 Windows 路径转换为 MSYS2 xorriso 可识别的 POSIX 路径 | 脚本先检查 `xorriso.exe` 同目录，再检查 `C:\msys64\usr\bin\cygpath.exe`。 |


**包含中文的项目路径：** 构建脚本会临时将 `cygpath` 的原生输出按 UTF-8 解码，并在启动 xorriso 前执行一次路径往返校验。因此，在 Windows PowerShell 5.1 下，项目位于 `D:\下载\XA-DOS` 这样的路径也应能正常处理。如果使用了自定义 MSYS2 locale，或往返校验失败，请将仓库移至纯英文路径（例如 `D:\XA-DOS`）后重新构建。
| Windows `tar.exe` | 解压 Limine 压缩包 | 当前 Windows 10/11 通常自带。 |
| 网络 | 首次下载 Limine | 本地缓存没有 Limine 文件时，脚本会下载官方二进制发行包。 |
| Python 3 | dev11 构建必需 | 构建脚本会汇编 `programs/PACMAN.XAS` 并生成校验后的 `pacman.inc` 安装载荷。 |

开发环境常见路径：

```text
C:\Program Files\LLVM\bin\clang.exe
C:\Program Files\LLVM\bin\ld.lld.exe
C:\msys64\usr\bin\xorriso.exe
C:\msys64\usr\bin\cygpath.exe
```

确保 LLVM 和 xorriso 在 PATH 中，或者在构建时传入可执行文件的完整路径。

### 构建命令

在项目根目录（`build.ps1` 所在目录）打开 PowerShell：

```powershell
Set-ExecutionPolicy -Scope Process Bypass -Force
.\build.ps1
```

执行策略只对当前 PowerShell 进程有效，不会修改系统全局策略。

构建脚本会把以下 36 个 C 编译单元编译为 `x86_64-unknown-none-elf`：

```text
kernel/main.c
kernel/arch/x86_64/io.c
kernel/arch/x86_64/pci_config.c
kernel/drivers/serial.c
kernel/drivers/keyboard.c
kernel/drivers/speaker.c
kernel/drivers/rtl8139.c
kernel/drivers/e1000.c
kernel/terminal.c
kernel/hardware/hwinfo.c
kernel/hardware/firmware.c
kernel/hardware/pci_scan.c
kernel/net/packet.c
kernel/net/state.c
kernel/net/stack.c
kernel/net/dhcp.c
kernel/net/dns.c
kernel/net/http.c
kernel/net/http_client.c
kernel/crypto/sha256.c
kernel/storage/block.c
kernel/storage/partition.c
kernel/storage/partition_edit.c
kernel/storage/ata_pio.c
kernel/memory/memmap.c
kernel/memory/pmm.c
kernel/memory/heap.c
kernel/memory/vmm.c
kernel/fs/ramfs.c
kernel/fs/pfs.c
kernel/exec/xae.c
kernel/exec/xae_vm.c
kernel/shell/shell.c
kernel/shell/pci_command.c
kernel/shell/storage_command.c
kernel/shell/network_command.c
```

构建使用 freestanding C11 参数，关闭 red zone 及浮点/SIMD 代码生成，最后由 `ld.lld` 根据 `linker.ld` 链接。

### 可选构建参数

```powershell
# 先删除 build 目录，再重新构建。
.\build.ps1 -Clean

# 工具不在 PATH 时显式指定路径。
.\build.ps1 `
    -ClangPath "C:\Program Files\LLVM\bin\clang.exe" `
    -LldPath "C:\Program Files\LLVM\bin\ld.lld.exe" `
    -XorrisoPath "C:\msys64\usr\bin\xorriso.exe"
```

`-Clean` 只删除项目中的 `build/`，不会删除 `tools/limine-cache/`。

### Limine 下载与缓存

当缓存中找不到需要的 Limine 启动文件时，`build.ps1` 会查询 Limine 官方 GitHub Releases API、下载二进制压缩包，并在 GitHub 提供 digest 时校验 SHA-256。随后脚本递归查找需要的文件，并复制到 `build/iso-root/`。缓存位于 `tools/limine-cache/`，不会提交到 Git。

### 构建产物与启动镜像范围

构建成功会生成：

```text
build\kernel.elf
build\iso-root\...
build\XA-DOS.iso
```

当前 xorriso 配方生成的是**光盘 ISO**，包含 BIOS 和 UEFI 光盘启动项。它有意不执行 `limine bios-install`：当前光盘镜像没有 appended EFI/GPT 分区布局，不适合执行该磁盘后处理步骤。当前主要测试目标是 VMware UEFI 虚拟光驱启动。不要把当前 ISO 当作已验证的 USB/GPT 混合镜像。

## VMware Workstation 启动

建议虚拟机配置：

| 设置 | 建议值 |
|---|---|
| 客户机系统 | Linux |
| 客户机版本 | Other Linux 6.x kernel 64-bit，或最接近的 Other 64-bit |
| 固件 | UEFI |
| Secure Boot | 关闭 |
| 内存 | 建议 2 GiB |
| CPU | 2 个虚拟核心 |
| CD/DVD | 选择 `build\XA-DOS.iso`，并勾选启动时连接 |
| 网络 | 物理接口默认 DOWN；`NET START` 优先启动 Intel 82545EM/E1000（8086:100F），否则回退到 RTL8139（10EC:8139）；不支持 VMXNET3 和其他网卡型号。 |
| 虚拟硬盘 | 仅传统 IDE ATA PIO 可用；测试时只连接可丢弃的 IDE 虚拟磁盘镜像，切勿连接含重要数据的磁盘。 |
| 虚拟硬盘 | 仅支持 legacy IDE ATA PIO LBA28；其他控制器不支持，首次测试必须使用可丢弃的 IDE 虚拟磁盘 |

当前 ISO 用于从虚拟光驱测试。如果启动失败，请记录 VMware 固件模式、Secure Boot 状态、ISO 完整路径和错误画面。

## Shell 命令参考

命令提示符显示当前 XARFS 目录，例如：

```text
OS:\>
OS:\SYSTEM>
OS:\NOTES>
```

命令不区分大小写。命令行最多输入 127 个字符。参数按空格或 Tab 分隔；当前 Shell 不支持包含空格的文件名。

### 内置命令

| 命令 | 语法 | 说明 |
|---|---|---|
| `HELP`、`?` | `HELP` | 显示内置命令。 |
| `VER`、`VERSION` | `VER` | 显示 XA-DOS 版本和运行时标识。 |
| `ECHO` | `ECHO 文本` | 输出剩余参数文本。 |
| `CLS`、`CLEAR` | `CLS` | 清空 framebuffer 终端。 |
| `MEM`、`MEMMAP` | `MEM` | 显示 PMM 页面数量、可用 RAM 估算、HHDM 偏移和 64 GiB 物理地址上限。 |
| `HW` | `HW` | 显示四页被动硬件报告，包括 CPUID、PMM、framebuffer 和 PCI 扫描摘要。 |
| `PCI` | `PCI` | 列出 PCI 功能（BDF、数字厂商/设备 ID、class/subclass），每页 8 项；只读枚举。 |
| `FWINFO` | `FWINFO` | 显示经过校验的 SMBIOS 与 ACPI 摘要。 |
| `FDISK` | `FDISK [N]`、`FDISK INIT N`、`FDISK CREATE N TYPE SIZE_MIB`、`FDISK DELETE N PART`、`FDISK TYPE N PART TYPE` | 预览并确认 MBR 主分区修改；GPT 保持只读，查看界面支持 PgUp/PgDn/Esc。 |
| `DISK` | `DISK PROBE/LIST/INFO/STATUS/PARTITIONS/VERIFY`、`DISK ARM-WRITE`、`DISK DISARM-WRITE` | 检查传统 ATA PIO 磁盘、错误状态和全盘只读验证；默认写保护。 |
| `PFS` | `PFS INFO/SPACE/CHECK/VERIFY/FORMAT/MOUNT/UNMOUNT/LS/CAT/WRITE/RM/RENAME/INSTALL PACMAN` | 管理 XAPFS v1 并安装 XA-PAC；文件列表和内容支持 PgUp/PgDn/Esc，修改需预览确认。 |
| `NET` | `NET START` / `NET STOP` | 显式启动/停止支持的 Intel 82545EM/E1000 或 RTL8139 网卡。 |
| `IFCONFIG`、`IP` | `IFCONFIG`、`IP ADDR` | 查看网络接口；使用 `IFCONFIG ETH0 INET ...` 配置 IPv4。 |
| `ROUTE` | `ROUTE SHOW / ADD / DEL` | 显示或更新 IPv4 路由。 |
| `PING` | `PING IPV4` | 发送一次 ICMPv4 Echo 请求。 |
| `DHCP` | `DHCP [INTERFACE]` | 获取初始 DHCP 租约。 |
| `DNS`、`NSLOOKUP` | `DNS NAME [SERVER-IP]` | 查询 IPv4 A 记录。 |
| `DOWNLOAD` | `DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME` | 通过明文 HTTP 下载最多 64 KiB 到已挂载的可写 XAPFS 卷；拒绝 HTTPS。 |
| `HTTP` | `HTTP GET URL FILE.NAME` | 有界 HTTP/1.0 GET 下载命令别名。 |
| `HEAP` | `HEAP` | 显示内核堆活动分配数和占用页面数。 |
| `VMSTAT` | `VMSTAT` | 显示当前 CR3、4 KiB 页面大小，并明确提示当前仍是共享地址空间。 |
| `BEEP` | `BEEP` | 播放 250 ms PC Speaker 音调。 |
| `DIR`、`LS` | `DIR [路径]` | 列出当前目录或指定路径；目标是文件时显示文件大小。 |
| `CD` | `CD [路径]` | 切换目录；不带路径时显示当前目录。 |
| `PWD` | `PWD` | 显示当前 XARFS 路径。 |
| `MKDIR` | `MKDIR 路径` | 创建目录。 |
| `TOUCH` | `TOUCH 路径` | 文件不存在时创建空文件。 |
| `WRITE` | `WRITE 文件 文本` | 创建或覆盖文本文件，文件内容为剩余文本。 |
| `APPEND` | `APPEND 文件 文本` | 追加文本；原文件非空且末尾不是换行时，会先插入换行。 |
| `CAT`、`TYPE` | `CAT 文件` | 输出文件内容。 |
| `RM`、`DEL`、`ERASE` | `RM 文件` | 删除文件。 |
| `RMDIR` | `RMDIR 目录` | 删除空目录。 |
| `TREE` | `TREE [路径]` | 递归显示目录树。 |
| `DF` | `DF` | 显示 XARFS 节点与数据占用；这是 RAM 文件系统统计，不是磁盘剩余空间。 |
| `RUN` | `RUN 文件.XAE` | 加载并同步执行 XAE v1/v2 字节码（优先当前挂载的 XAPFS，再回退 XARFS）。 |
| `PACMAN` | `PACMAN` | 运行已安装在当前挂载 XAPFS 上的 XA-PAC 游戏。 |
| `XAEINFO` | `XAEINFO 文件.XAE` | 校验并显示 XAE v1/v2 文件头信息。 |
| `PS` | `PS` | 显示最近 8 条 XAE 执行记录，不是调度器或 Unix 进程表。 |
| `HISTORY` | `HISTORY` | 显示命令历史。 |
| `CLEARHIST` | `CLEARHIST` | 清空命令历史。 |
| `OS:` | `OS:` | 返回 `OS:` 卷的根目录。 |
| `SHUTDOWN`、`POWEROFF` | `SHUTDOWN` | 停止 CPU 并显示安全关机提示；不会执行 ACPI 电源关闭。 |
| `REBOOT`、`RESTART` | `REBOOT` | 通过 8042 键盘控制器接口请求复位；如果复位未发生，CPU 会停机。 |

### 键盘操作

| 按键 | 行为 |
|---|---|
| 可打印字符 | 在输入行末尾追加字符。 |
| `Backspace` | 删除最后一个字符；空行按下时发出短蜂鸣。 |
| `Up` | 从最多 16 条命令历史中向较早记录回溯。 |
| `Down` | 向较新的历史记录移动；超过最新记录后恢复正在输入的草稿。 |
| `Tab` | 命令位置补全内置命令；其他位置补全 XARFS 路径组件。 |
| `Left` / `Right` | 尚未实现输入行光标编辑；当前会发出短蜂鸣。 |
| `PgUp` / `PgDn` | 在普通 Shell 提示符下按屏幕页浏览 256 行终端历史；在 `HW`、`PCI`、`FDISK` 和磁盘/PFS 报告中切换各自缓存页。 |
| `Esc` | 退出分页报告/查看器或 XA-PAC 并返回 Shell。 |
| `Caps Lock` / `Shift` | 基本 US 键盘映射处理。 |

命令历史仅保存在 RAM 中，重启后清空。连续重复的命令（忽略大小写）不会重复保存。

### 示例会话

```text
OS:\> VER
OS:\> LS
OS:\> CAT README.TXT
OS:\> MKDIR NOTES
OS:\> CD NOTES
OS:\NOTES> TOUCH TODO.TXT
OS:\NOTES> WRITE TODO.TXT Implement a block device.
OS:\NOTES> APPEND TODO.TXT Add persistent storage later.
OS:\NOTES> CAT TODO.TXT
OS:\NOTES> CD ..
OS:\> TREE
OS:\> DF
OS:\> MEM
OS:\> HEAP
OS:\> VMSTAT
OS:\> HISTORY
```

## XARFS 文件系统

XARFS 0.1 是**易失性 RAM 文件系统**，每次启动时重新初始化。它不是磁盘格式，重启后文件内容会丢失。

### 容量与路径规则

| 属性 | 当前限制/行为 |
|---|---|
| 根卷 | `OS:\` |
| 节点槽位 | 总计 64 个（含根目录），最多 63 个可分配条目 |
| 名称长度 | 1–23 个字符 |
| 路径长度 | 最多 127 个字符（另加 NUL） |
| 文件数据 | 每个文件最多 4096 字节 |
| 查找方式 | ASCII 大小写不敏感 |
| 分隔符 | `/` 和 `\` 都支持 |
| 相对路径 | 相对于当前工作目录 |
| 绝对路径 | `OS:\...` 或以 `/` 开头的路径 |
| 特殊路径段 | `.` 和 `..` |
| 其他卷 | 不支持，`B:`–`Z:` 尚未挂载 |

节点表和文件负载数组静态保留在内核 BSS 中。每个节点（包括目录节点）都带有一个文件数据缓冲区，节点总数固定，不会动态扩展。

### 文件系统示例

```text
OS:\> MKDIR PROJECT
OS:\> CD PROJECT
OS:\PROJECT> TOUCH README.TXT
OS:\PROJECT> WRITE README.TXT XA-DOS test file.
OS:\PROJECT> APPEND README.TXT A second line.
OS:\PROJECT> CAT README.TXT
OS:\PROJECT> PWD
OS:\PROJECT> CD ..
OS:\> TREE
OS:\> RM PROJECT\README.TXT
OS:\> RMDIR PROJECT
```

`WRITE` 将第一个空白分隔的单词视为路径，其余部分视为文件内容。`APPEND` 使用相同的解析方式。当前版本不支持带引号的路径或包含空格的文件名。`RMDIR` 只能删除空目录。

### 内核二进制文件 API

内核代码可以绕过 Shell 文本命令，直接读写可执行文件等二进制负载：

```c
xa_fs_result_t xa_fs_write_bytes(const char *path,
                                 const void *data,
                                 size_t size);

xa_fs_result_t xa_fs_read_bytes(const char *path,
                                void *buffer,
                                size_t capacity,
                                size_t *size_out);
```

完整 XARFS 声明和错误码见 [`include/xa_fs.h`](include/xa_fs.h) 与 [`docs/XARFS.md`](docs/XARFS.md)。

## XAS v2、XAE v2 与 XA-PAC

XAS 是 XA-VM 的人类可读汇编源码语言。`tools/xaecc.py` 是运行在宿主机上的 Python 3 汇编器，输出 XAE v2 字节码，不生成 x86-64 原生机器码。内核仍兼容加载 XAE v1 镜像。

### 编译 XAS

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
python .\tools\xaecc.py .\programs\PACMAN.XAS .\build\PACMAN.XAE
Format-Hex .\build\PACMAN.XAE
```

新格式前四个字节为 `XAE2`。汇编器检查指令操作数、标签、相对分支、数据长度和私有内存大小。完整镜像最大 16 KiB，VM 私有内存最大 8 KiB。

### XAS v2 示例

```asm
; 小型交互程序。完整游戏见 programs/PACMAN.XAS。
MEMORY 128
START:
    CLS
    PRINTLN "XA-VM V2 READY"
    KEYPOLL R0
    CMPI R0, 27
    JE DONE
    YIELD 20
    JMP START
DONE:
    PRINTLN "EXIT"
    HALT
```

XAS v2 增加终端操作（`CLS`、`LOCATE`、`PUTCHAR`、`COLOR`）、键盘轮询（`KEYPOLL`）、单调时间（`TIME`）、协作等待（`YIELD`）、整数比较和条件分支（`CMP`、`CMPI`、`JE`、`JNE`、`JLT`、`JGT`）、固定调用/返回栈，以及有界私有内存字节读写（`LOAD8`、`STORE8`、`LOAD8I`、`STORE8I`）。提供八个 64 位寄存器。`YIELD` 不是调度器：它通过定时器等待并重置 VM 指令片段预算。

语法见 [`docs/XAS.md`](docs/XAS.md)，可执行格式、opcode 与安全限制见 [`docs/XAE.md`](docs/XAE.md)。

### 安装和运行 XA-PAC

完整游戏逻辑位于 [`programs/PACMAN.XAS`](programs/PACMAN.XAS)，包含 17×9 迷宫、WASD/方向键移动、墙壁碰撞、豆子收集、得分、三条生命、一个追踪幽灵、一个巡逻幽灵、胜利/失败状态和 Esc 退出。

Windows 构建会自动汇编游戏，并将经过校验的 XAE 镜像作为一次性安装载荷加入内核。游戏不会在每次启动时复制到 XARFS。准备并挂载一个明确选择的可写 XAPFS v1 测试卷后执行：

```text
PFS INSTALL PACMAN
PACMAN
```

安装器会预览替换行为并要求按 `Y`。`PACMAN` 从已挂载的持久化 XAPFS 卷运行 `PACMAN.XAE`；也可以使用 `RUN PACMAN.XAE`。重启后，需要重新探测并挂载同一个 XAPFS 卷。只读挂载足以运行已经安装的游戏。

控制：`W/A/S/D` 或方向键移动；`Esc` 退出并返回 XA-DOS。当前是紧凑的第一版 XA-PAC，并非逐像素复刻所有经典街机机制。

安装、操作和验证范围见 [`docs/XA-PAC.md`](docs/XA-PAC.md)。

## 内核接口

公开的内核声明按子系统放在 `include/`：

| 头文件 | 接口范围 |
|---|---|
| [`xa.h`](include/xa.h) | 架构 I/O、串口、framebuffer 终端、键盘、蜂鸣器、PIT 定时器、Shell 入口 |
| [`xa_fs.h`](include/xa_fs.h) | XARFS 路径、目录、文本文件、二进制读写和补全 |
| [`xa_memory.h`](include/xa_memory.h) | PMM 页面分配、HHDM 物理地址转换、内核堆、当前 CR3 的 VMM |
| [`xa_exec.h`](include/xa_exec.h) | XAE 文件头、VM 进程状态、运行/信息/历史函数 |

这些是**内核内部 C 接口**，不是稳定的用户态 API。XAE v2 只通过 `xa_vm_host_t` 获得受限的终端、键盘、时间和 YIELD 回调，不会获得通用内核函数、任意文件系统或网络调用。系统仍没有 Ring 3 系统调用入口或独立用户态 ABI。

完整函数原型、参数、返回值与内存所有权说明见 [`docs/KERNEL_API.md`](docs/KERNEL_API.md)。

## 测试与验证

当前验证记录见 [`docs/TESTING.md`](docs/TESTING.md)。文档会区分主机侧测试与目标虚拟机启动测试。

已在开发容器中验证（实际命令和报告以 `docs/TESTING.md` 为准）：

- 全部 36 个内核 C 编译单元交叉编译为 `x86_64-unknown-none-elf`，启用严格警告后 LLD 成功链接 ELF64 内核。
- XARFS 目录、路径、文本/二进制读写和补全测试。
- XAE v1 兼容、v2 汇编器输出、VM 执行、私有内存边界、键盘/时间/YIELD 宿主服务、模拟 XA-PAC 游戏循环及损坏校验拒绝测试。
- PMM 分配/释放、重复释放拒绝、Heap 分配/释放和页面计数测试。
- PS/2 扫描码、Shell 历史/草稿恢复、内置命令补全、XARFS 路径补全，以及模拟 PCI 桥接/多功能枚举测试。
- 23 组 ASan/UBSan 主机测试，另有 4 项 XAS 汇编器单元测试；包含 XAE v2 边界/宿主服务/指令预算，以及通过模拟键盘和终端执行真实编译后的 XA-PAC 字节码。
- 对固件、存储、E1000、RTL8139、IPv4、DHCP/DNS 与 Shell 网络/存储模块执行 Clang 静态分析。

仍需在目标 Windows 主机确认：

- 执行当前发布版 `build.ps1` 并创建 `build\XA-DOS.iso`。
- 使用 UEFI 光驱启动，在 VMware Workstation 中启动这份确切的 1.0.0-dev11 ISO，并关闭 Secure Boot。
- 在 VMware 中手动测试终端、键盘、内存、文件系统、XAE v1/v2 和 XA-PAC。

## 已知限制

- **PCI 范围有限：** 当前只使用传统 CF8/CFC 配置机制，不支持 PCIe ECAM 和扩展能力列表。枚举器不做 BAR 大小探测；E1000 与 RTL8139 驱动只为各自资源启用必要的 MMIO/I/O 与 Bus Master。真实硬件仍需验证。
- **磁盘兼容性有限：** 只支持 legacy IDE ATA PIO LBA28，不支持 AHCI/NVMe/SCSI/virtio/USB 存储。XAPFS 是实验性平面文件系统，不是 FAT/NTFS，格式化是破坏性操作。
- **双文件系统并存：** `OS:` 仍为易失性 XARFS；XAPFS 使用单独的 `PFS` 命令选择和挂载，不自动替换或扩展 XARFS 的盘符命名空间。
- **网络驱动范围有限：** 只支持 Intel 82545EM（`8086:100F`）和 RTL8139（`10EC:8139`）；其他 E1000 型号、VMXNET3、RTL8125 或 Wi-Fi 均不支持。实际网卡收发仍需在 VMware 或兼容硬件上验证。
- **网络协议不完整：** TCP 目前只是有界同步客户端交换，不是通用 Socket/监听/并发系统。HTTP 仅支持明文、状态码 200、最大 64 KiB、无重定向和认证。HTTPS/TLS、TFTP、IPv6、DHCP 续租/释放和 DNSSEC 未实现。
- **没有通用宿主机到客户机文件传输：** 构建只将 XA-PAC 镜像作为一次性安装载荷嵌入内核。其他应用必须已经位于 XAPFS，或通过受支持的文件路径（例如有界 HTTP 下载）进入系统；当前没有拖放/USB 导入设施。
- **没有通用应用 ABI：** XAE v2 只提供受限终端、键盘、时间和 YIELD 服务；没有通用文件/网络 API、进程隔离、调度器或原生代码执行。
- **没有原生 XAE：** 当前 XA-VM 不能运行 NASM 生成的机器码。原生 x86-64 程序执行是未来设计，不属于 v1。
- **没有用户态：** 尚无 Ring 3 切换、每进程独立地址空间、独立进程栈或用户/内核隔离。
- **没有调度器：** `RUN` 同步执行；`PS` 是有界的执行历史，不是并发进程管理。
- **当前硬件报告仍非完整硬件清单：** 已解析部分 SMBIOS/ACPI 信息并列出传统 PCI 功能，但不解析所有固件结构、不获取磁盘 SMART 健康状态，也不枚举 USB 外设。
- **TCP/HTTP 范围有限：** 暂无持久 Socket 对象、TCP 监听/并发、`NETSTAT`、`TELNET`、`NC`、`TRACEROUTE`、TFTP、HTTPS/TLS、重定向和断点续传；DHCP 续租和 DNS 缓存也未实现。
- **内存管理仍属启动阶段实现：** PMM 物理地址上限 64 GiB，且不支持 SMP；内核堆按整个 4 KiB 页分配；VMM 修改当前共享地址空间，不拆分大页，也没有跨 CPU TLB shootdown。
- **输入设备有限：** 仅支持 PS/2 set-1 轮询键盘，不支持 USB HID；尚无 Left/Right 输入行光标编辑。
- **电源管理有限：** `SHUTDOWN` 只会停止 CPU，不执行 ACPI 电源关闭。
- **启动介质有限：** 当前构建目标是光盘 ISO；USB/GPT 混合启动和 BIOS 启动未经验证。
- **没有兼容层：** 不能运行 DOS、Windows、Linux 或 macOS 应用程序。
- **不具备实时/航天认证能力：** 没有经过认证的 RTOS 行为、看门狗/冗余架构、辐射故障缓解、ECC 策略或形式化验证。

## 项目文档

- [`docs/XAS.md`](docs/XAS.md) — XAS v2 语法、指令、操作数、标签和示例。
- [`docs/XA-PAC.md`](docs/XA-PAC.md) — XA-PAC 游戏玩法、安装到 XAPFS、按键和测试范围。
- [`docs/XAE.md`](docs/XAE.md) — XAE v1/v2 二进制布局、opcode 编码、校验和 VM 行为。
- [`docs/XARFS.md`](docs/XARFS.md) — 文件系统结构、路径语义、命令和二进制 API。
- [`docs/MEMORY.md`](docs/MEMORY.md) — PMM、Heap、VMM 设计与限制。
- [`docs/HARDWARE_INSPECTOR.md`](docs/HARDWARE_INSPECTOR.md) — HW 报告范围、数据来源、被动模式边界和后续扩展。
- [`docs/PCI_DISCOVERY.md`](docs/PCI_DISCOVERY.md) — PCI 枚举范围、安全边界和 `PCI` 命令。
- [`docs/FIRMWARE.md`](docs/FIRMWARE.md) — Limine 地址处理、SMBIOS/ACPI 校验和设备激活边界。
- [`docs/NETWORKING.md`](docs/NETWORKING.md) — 网络收发路径、网卡范围、TCP/HTTP 命令和安全边界。
- [`docs/TCP_SOCKET.md`](docs/TCP_SOCKET.md) — 有界 TCP 客户端传输和明确限制。
- [`docs/HTTP_DOWNLOAD.md`](docs/HTTP_DOWNLOAD.md) — HTTP 解析、下载限制、XAPFS 提交/回读和安全边界。
- [`docs/FDISK.md`](docs/FDISK.md) — MBR edit safety, disk diagnostics, and XAPFS v1 commands.
- [`docs/BLOCK_STORAGE.md`](docs/BLOCK_STORAGE.md) — ATA PIO、分区切片和 XAPFS 存储行为。
- [`docs/XAPFS.md`](docs/XAPFS.md) — XAPFS v1 布局和元数据提交协议。
- [`docs/KERNEL_API.md`](docs/KERNEL_API.md) — 内核 C 接口和返回值语义。
- [`docs/TESTING.md`](docs/TESTING.md) — 已验证与尚未验证的项目。
- [`docs/ROADMAP.md`](docs/ROADMAP.md) — 开发路线图。
- [`docs/GITHUB_RELEASE.md`](docs/GITHUB_RELEASE.md) — 首次公开发布清单。
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — 贡献与测试要求。
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — Limine 和第三方许可证声明。

## 参与贡献

欢迎提交 Bug 报告、文档改进和专注于单一问题的 Pull Request。请先阅读 [`CONTRIBUTING.md`](CONTRIBUTING.md)。报告问题时提供精确复现步骤，并区分 VMware 实测与主机侧测试。不要把计划中的功能描述为已经实现。

## 许可证

XA-DOS 项目源码采用 MIT License。Limine 等第三方组件仍受各自许可证约束，详见 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。
