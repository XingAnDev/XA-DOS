# XA-DOS

**一个独立、实验性的 x86-64 命令行操作系统。**

[English README](README.md)

> **当前版本：0.0.6（实验性预览版）**。本项目用于操作系统开发学习、源码研究和虚拟机实验，不适用于生产环境、安全关键设备或真实航天器。

XA-DOS 是独立内核项目，不是 Linux 发行版。它使用 Limine 启动协议，主要使用 freestanding C 编写，目标平台为 x86-64，并提供自己的文本终端、命令解释器、易失性文件系统、基础内存管理器和字节码运行时。

---

## 目录

- [项目状态](#项目状态)
- [0.0.6 功能](#006-功能)
- [系统架构](#系统架构)
- [源码目录](#源码目录)
- [Windows 构建](#windows-1011-构建)
- [VMware 启动](#vmware-workstation-启动)
- [Shell 命令参考](#shell-命令参考)
- [XARFS 文件系统](#xarfs-文件系统)
- [编写与编译 XAS 程序](#编写与编译-xas-程序)
- [将 XAE 程序嵌入内核镜像](#将-xae-程序嵌入内核镜像)
- [XAE v1 可执行格式](#xae-v1-可执行格式)
- [内核接口](#内核接口)
- [测试与验证](#测试与验证)
- [已知限制](#已知限制)
- [项目文档](#项目文档)
- [参与贡献](#参与贡献)
- [许可证](#许可证)

## 项目状态

XA-DOS 0.0.6 是一个早期的内核与运行时集成里程碑。开发容器中已成功将全部 13 个内核 C 编译单元交叉编译，并链接为 x86-64 ELF64 内核。主机侧 AddressSanitizer/UndefinedBehaviorSanitizer 测试覆盖文件系统、字节码运行时、内存分配器、键盘扫描码、命令历史和补全逻辑。

## 硬件验证

XA-DOS 0.0.6 已成功启动，并在物理 x86-64 硬件上进行了测试。

已验证的硬件配置：

| 组件 | 配置 |
|---|---|
| 架构 | x86-64 |
| CPU | 双核 x86 处理器 |
| 内存 | 2 GB RAM |
| 环境 | 物理硬件 |

维护人员报告所有实现的功能在物理硬件测试中均正常工作。

XA-DOS 也在 VMware Workstation 中进行了测试。

## 0.0.6 功能

### 启动与终端

- Limine 启动协议、x86-64 ELF 内核和高半区内核链接地址。
- 32 位 RGB framebuffer 文本终端，内置位图字体。
- PS/2 set-1 轮询键盘驱动。
- 等待输入时显示 DOS 风格闪烁块光标（500 ms 切换间隔）。
- 在空命令行按 Backspace 时通过 PC Speaker 发出短提示音。
- 基于 PIT 的毫秒等待函数和 PC Speaker 音调输出。

### Shell 交互

- 内置命令名称不区分大小写。
- Up/Down 方向键命令历史，最多保存 16 条。
- Tab 补全内置命令和 XARFS 路径组件。
- 多个匹配项时补全公共前缀并显示候选项。
- 命令输入缓冲区为 128 字节（最多 127 个字符，另加 NUL 终止符）。

### XARFS 文件系统

- 挂载为 `OS:\` 的层次化易失性 RAM 文件系统。
- 总计 64 个节点槽位（包括根目录），最多可分配 63 个文件/目录。
- 文件名最多 23 个字符，单个文件最多 4096 字节。
- 路径查找不区分 ASCII 大小写，同时支持 `/` 和 `\` 分隔符。
- Shell 文本命令和内核二进制读写 API。

### 内存子系统

- 根据 Limine usable memory map 与 HHDM 响应初始化物理页分配器。
- 4 KiB 页面，首次适配连续页分配，分配时清零，释放前检查页面状态。
- 通过 `kmalloc()` / `kfree()` 提供按页分配的内核堆。
- 当前 CR3 地址空间的 4 KiB 页映射、地址转换和解除映射函数。

### XAE 运行时

- XAE v1 可执行文件容器，包含 32 字节文件头和 FNV-1a 负载校验。
- XA-VM 字节码解释器，具有 8 个 64 位寄存器和 100,000 条指令执行上限。
- Python 3 汇编器：`tools/xaecc.py`。
- `programs/` 中提供 `.XAS` 示例。
- `HELLO.XAE` 示例会嵌入启动时初始化的 RAM 文件系统。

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
6. 初始化 XARFS，并创建 `README.TXT` 和 `SYSTEM/VERSION.TXT`。
7. 初始化 XAE 运行时，将内置的 `HELLO.XAE` 注册到 RAM 文件系统。
8. 播放启动提示音并进入命令解释器。

## 源码目录

```text
XA-DOS/
├── .github/                 GitHub Issue / Pull Request 模板
├── docs/                    架构与子系统文档
│   ├── GITHUB_RELEASE.md
│   ├── KERNEL_API.md
│   ├── MEMORY.md
│   ├── ROADMAP.md
│   ├── TESTING.md
│   ├── XAE.md
│   ├── XARFS.md
│   └── XAS.md
├── include/
│   ├── limine_min.h         最小 Limine 请求声明
│   ├── xa.h                 核心、终端、键盘、定时器、蜂鸣器接口
│   ├── xa_exec.h            XAE 运行时声明
│   ├── xa_fs.h              XARFS API
│   └── xa_memory.h          PMM、Heap、VMM API
├── kernel/
│   ├── drivers/             PS/2 键盘、串口、PC Speaker/PIT
│   ├── exec/                XAE 解释器和内置 HELLO 程序数据
│   ├── fs/                  XARFS RAM 文件系统
│   ├── memory/              内存映射、PMM、Heap、VMM
│   ├── shell/               命令解释器、历史、补全
│   ├── main.c               Limine 请求和内核初始化
│   └── terminal.c           Framebuffer 终端与位图字体
├── programs/
│   ├── COUNT.XAS            XA-VM 循环示例
│   └── HELLO.XAS            内置 XAE 示例程序源代码
├── tools/
│   ├── xaecc.py             XAS 到 XAE v1 的汇编器
│   └── xae2inc.py           校验 XAE 并生成 C include 的工具
├── build.ps1                Windows PowerShell ISO 构建脚本
├── limine.conf              Limine 启动菜单项
├── linker.ld                x86-64 内核链接脚本
├── LICENSE
├── README.md
└── README.zh-CN.md
```

`build/`、`tools/limine-cache/`、目标文件、ELF、ISO、Python 缓存和生成的 `.XAE` 文件属于构建产物，已通过 `.gitignore` 排除。

## Windows 10/11 构建

当前支持的构建方式是 Windows PowerShell。**构建内核不要求 WSL、Ubuntu、GCC、NASM 或 Linux 虚拟机。** NASM 也不参与 XAE v1：当前 XAE v1 是由 Python 汇编器生成的虚拟机字节码，具体见下文。

### 必需工具

| 工具 | 用途 | 说明 |
|---|---|---|
| Windows PowerShell | 执行 `build.ps1` | Windows 10/11 环境；可使用系统 PowerShell 或 PowerShell 7。 |
| Windows 版 LLVM | C 编译和 ELF 链接 | 必须有 `clang.exe` 和 `ld.lld.exe`；脚本会检查 PATH 和 `C:\Program Files\LLVM\bin`。 |
| xorriso | 制作光盘 ISO | 常见做法是通过 MSYS2 安装 `xorriso` 包。 |
| cygpath | 将 Windows 路径转换为 MSYS2 xorriso 可识别的 POSIX 路径 | 脚本先检查 `xorriso.exe` 同目录，再检查 `C:\msys64\usr\bin\cygpath.exe`。 |
| Windows `tar.exe` | 解压 Limine 压缩包 | 当前 Windows 10/11 通常自带。 |
| 网络 | 首次下载 Limine | 本地缓存没有 Limine 文件时，脚本会下载官方二进制发行包。 |
| Python 3 | 仅用于汇编 `.XAS` 程序 | 构建内核和 ISO 本身不需要 Python。 |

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

构建脚本会把以下 13 个 C 编译单元编译为 `x86_64-unknown-none-elf`：

```text
kernel/main.c
kernel/arch/x86_64/io.c
kernel/drivers/serial.c
kernel/drivers/keyboard.c
kernel/drivers/speaker.c
kernel/terminal.c
kernel/memory/memmap.c
kernel/memory/pmm.c
kernel/memory/heap.c
kernel/memory/vmm.c
kernel/fs/ramfs.c
kernel/exec/xae.c
kernel/shell/shell.c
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
| 网络 | XA-DOS 0.0.6 不需要网络 |
| 虚拟硬盘 | 当前文件系统不使用硬盘；可创建或连接，但 XA-DOS 尚无磁盘驱动 |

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
| `RUN` | `RUN 文件.XAE` | 加载并同步执行 XAE v1 字节码。 |
| `XAEINFO` | `XAEINFO 文件.XAE` | 校验并显示 XAE v1 文件头信息。 |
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

## 编写与编译 XAS 程序

XAS 是当前 XA-VM 汇编器使用的源代码语法。汇编器是主机端 Python 3 工具，**不会在 XA-DOS 内部运行**。

### 编译项目示例

在仓库根目录执行（首次汇编时，先创建输出目录）：

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
```

成功时会输出类似：

```text
XAE v1: 150 bytes -> build\HELLO.XAE
```

具体文件大小取决于程序内容。

### 编写自己的程序

创建 `programs\SW.XAS`：

```asm
; 完整行注释可以以 ';' 或 '#' 开头。
; XA-VM 提供 8 个 64 位整数寄存器：R0 到 R7。

PRINTLN "HELLO FROM SW.XAS"
MOV R0, 40
ADD R0, 2
PRINT "ANSWER: "
PRINTI R0
NEWLINE
HALT
```

编译：

```powershell
python .\tools\xaecc.py .\programs\SW.XAS .\build\SW.XAE
```

检查文件头（前四字节必须是 ASCII `XAE1`）：

```powershell
Format-Hex .\build\SW.XAE
```

### XAS 语句速查

| 语句 | 语法 | 含义 |
|---|---|---|
| `HALT` | `HALT` | 以退出码 0 停止。 |
| `EXIT` | `EXIT 0..255` | 以指定的 8 位退出码停止。 |
| `PRINT` | `PRINT "文本"` | 输出数据段中的 ASCII 字符串。 |
| `PRINTLN` | `PRINTLN "文本"` | 输出 ASCII 字符串并换行。 |
| `PRINTI` | `PRINTI R0` | 以十进制输出无符号寄存器值。 |
| `NEWLINE` | `NEWLINE` | 输出换行。 |
| `MOV` | `MOV R0, 42` | 将无符号 64 位立即数写入寄存器。 |
| `ADD` | `ADD R0, 2` | 寄存器加立即数（按 2^64 取模）。 |
| `SUB` | `SUB R0, 1` | 寄存器减立即数（按 2^64 取模）。 |
| `JMP` | `JMP LOOP` | 无条件相对跳转到标签。 |
| `JNZ` | `JNZ R0, LOOP` | 寄存器非零时跳转到标签。 |

更完整的语法、示例、跳转范围和暂不支持的功能见 [`docs/XAS.md`](docs/XAS.md) 与 [`docs/XAE.md`](docs/XAE.md)。

## 将 XAE 程序嵌入内核镜像

当前运行中的内核无法直接从 Windows 主机导入文件。XARFS 只有 RAM 存储，也没有磁盘、USB、网络或运行时主机文件传输驱动。因此，新编译的 XAE 程序需要嵌入内核构建（或通过未来实现的导入机制提供）。

仓库提供 `tools/xae2inc.py`，用于校验 XAE v1 文件并生成 C 字节数组 include 文件。

### 1. 汇编程序

```powershell
python .\tools\xaecc.py .\programs\SW.XAS .\build\SW.XAE
```

### 2. 将 XAE 二进制转换为 C include

```powershell
python .\tools\xae2inc.py .\build\SW.XAE .\kernel\exec\sw.inc

# 如果 sw.inc 已存在，并且确认要重新生成：
python .\tools\xae2inc.py .\build\SW.XAE .\kernel\exec\sw.inc --force
```

转换工具会检查 `XAE1` 文件头、版本、目标、文件头大小、标志位、代码/数据长度、入口偏移、4096 字节镜像上限和 FNV-1a 校验值，然后再生成 include。它不会自动修改 `xae.c`。

### 3. 在 `kernel/exec/xae.c` 注册镜像

在现有 `demo_image` 声明附近添加：

```c
static const uint8_t sw_image[] = {
#include "sw.inc"
};
```

在 `xa_exec_init()` 中保留 HELLO 注册，并增加：

```c
(void)xa_fs_write_bytes("SW.XAE", sw_image, sizeof(sw_image));
```

启动初始化顺序会先调用 `xa_fs_init()`，再调用 `xa_exec_init()`，所以内嵌程序会在每次启动时写入刚初始化的 `OS:\` RAM 文件系统。这里的 `(void)` 沿用当前演示程序注册风格；更严谨的实现应检查 `xa_fs_result_t` 返回值并报告注册失败。

### 4. 重新构建并启动

```powershell
.\build.ps1
```

将新生成的 `build\XA-DOS.iso` 挂载到 VMware，启动后执行：

```text
OS:\> DIR
OS:\> XAEINFO SW.XAE
OS:\> RUN SW.XAE
```

生成的 `sw.inc` 是源码 include。如果要分发内嵌应用，可以提交该文件；`build/` 下的 `.XAE` 构建产物默认被忽略。请同时保留 `programs/` 中的 `.XAS` 源码，以便重新汇编。

**重要：** `xaecc.py` 成功只代表主机端 `.XAE` 已生成，并不会自动把程序复制进 XARFS。嵌入内核并在启动初始化中注册，是独立步骤。

## XAE v1 可执行格式

XAE v1 是运行于 x86-64 内核之上的 **XA-VM 字节码容器**。它不是 ELF，不是原生 x86-64 机器码，也不是 NASM 目标文件。

32 字节小端序文件头：

| 偏移 | 字段 | 类型 | 含义 |
|---:|---|---|---|
| 0 | `magic` | 4 字节 | ASCII `XAE1` |
| 4 | `version` | u16 | `1` |
| 6 | `target` | u16 | `0x8664`（x86-64 主机） |
| 8 | `header_size` | u32 | `32` |
| 12 | `flags` | u32 | `1`（XA-VM 字节码） |
| 16 | `code_size` | u32 | 字节码长度 |
| 20 | `data_size` | u32 | 数据段长度 |
| 24 | `entry_offset` | u32 | 代码段中的入口字节偏移 |
| 28 | `checksum` | u32 | `code || data` 的 FNV-1a |

文件头后面依次为代码段和数据段。完整镜像必须符合当前 XARFS 的 4096 字节单文件限制。加载器会拒绝错误的标识、版本、目标、标志、长度、入口偏移和校验值。

解释器提供 8 个 64 位寄存器、整数运算、输出、条件/无条件相对跳转和退出。程序同步执行，最多执行 100,000 条指令；遇到未知 opcode 或非法操作数会发生 fault。当前没有栈、内存读写指令、系统调用 ABI、文件 API、键盘 API、动态加载器或原生 x86-64 指令执行。

字节级 opcode 编码见 [`docs/XAE.md`](docs/XAE.md)，源代码语法见 [`docs/XAS.md`](docs/XAS.md)。

## 内核接口

公开的内核声明按子系统放在 `include/`：

| 头文件 | 接口范围 |
|---|---|
| [`xa.h`](include/xa.h) | 架构 I/O、串口、framebuffer 终端、键盘、蜂鸣器、PIT 定时器、Shell 入口 |
| [`xa_fs.h`](include/xa_fs.h) | XARFS 路径、目录、文本文件、二进制读写和补全 |
| [`xa_memory.h`](include/xa_memory.h) | PMM 页面分配、HHDM 物理地址转换、内核堆、当前 CR3 的 VMM |
| [`xa_exec.h`](include/xa_exec.h) | XAE 文件头、VM 进程状态、运行/信息/历史函数 |

这些是**内核内部 C 接口**，不是稳定的用户态 API。当前 XAE VM 没有向 guest 程序提供系统调用。特别是，XAE 代码目前不能调用 `xa_fs_read_bytes()`、`kmalloc()`、键盘输入或任意内核函数。必须先设计用户态 ABI，才能让 XAE 应用安全地使用操作系统服务。

完整函数原型、参数、返回值与内存所有权说明见 [`docs/KERNEL_API.md`](docs/KERNEL_API.md)。

## 测试与验证

当前验证记录见 [`docs/TESTING.md`](docs/TESTING.md)。文档会区分主机侧测试与目标虚拟机启动测试。

已在开发容器中验证：

- 全部 13 个内核 C 编译单元交叉编译为 `x86_64-unknown-none-elf`，启用严格警告后 LLD 成功链接 ELF64 内核。
- XARFS 目录、路径、文本/二进制读写和补全测试。
- XAE 汇编器输出、HELLO 执行、COUNT 循环、执行历史和损坏校验拒绝测试。
- PMM 分配/释放、重复释放拒绝、Heap 分配/释放和页面计数测试。
- PS/2 扫描码、Shell 历史/草稿恢复、内置命令补全和 XARFS 路径补全测试。

仍需在目标 Windows 主机确认：

- 执行当前发布版 `build.ps1` 并创建 `build\XA-DOS.iso`。
- 使用 UEFI 光驱启动，在 VMware Workstation 中启动这份确切的 0.0.6 ISO，并关闭 Secure Boot。
- 在 VMware 中手动测试终端、键盘、内存、文件系统和 XAE 命令。

## 已知限制

- **没有持久化存储：** XARFS 内容重启后丢失。没有 AHCI/NVMe/virtio/SCSI 磁盘驱动，也没有分区和磁盘文件系统实现。
- **只有一个卷：** 目前只有 `OS:`，未挂载 `B:`–`Z:`。
- **没有运行时主机导入：** 主机生成的新 `.XAE` 当前必须嵌入内核镜像后才能使用。
- **没有 XAE 系统调用 ABI：** XAE v1 只能执行已定义的字节码操作和终端输出。
- **没有原生 XAE：** 当前 XA-VM 不能运行 NASM 生成的机器码。原生 x86-64 程序执行是未来设计，不属于 v1。
- **没有用户态：** 尚无 Ring 3 切换、每进程独立地址空间、独立进程栈或用户/内核隔离。
- **没有调度器：** `RUN` 同步执行；`PS` 是有界的执行历史，不是并发进程管理。
- **内存管理仍属启动阶段实现：** PMM 物理地址上限 64 GiB，且不支持 SMP；内核堆按整个 4 KiB 页分配；VMM 修改当前共享地址空间，不拆分大页，也没有跨 CPU TLB shootdown。
- **输入设备有限：** 仅支持 PS/2 set-1 轮询键盘，不支持 USB HID；尚无 Left/Right 输入行光标编辑。
- **电源管理有限：** `SHUTDOWN` 只会停止 CPU，不执行 ACPI 电源关闭。
- **启动介质有限：** 当前构建目标是光盘 ISO；USB/GPT 混合启动和 BIOS 启动未经验证。
- **没有兼容层：** 不能运行 DOS、Windows、Linux 或 macOS 应用程序。
- **不具备实时/航天认证能力：** 没有经过认证的 RTOS 行为、看门狗/冗余架构、辐射故障缓解、ECC 策略或形式化验证。

## 项目文档

- [`docs/XAS.md`](docs/XAS.md) — XAS 语法、指令、操作数、标签和示例。
- [`docs/XAE.md`](docs/XAE.md) — XAE v1 二进制布局、opcode 编码、校验和 VM 行为。
- [`docs/XARFS.md`](docs/XARFS.md) — 文件系统结构、路径语义、命令和二进制 API。
- [`docs/MEMORY.md`](docs/MEMORY.md) — PMM、Heap、VMM 设计与限制。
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
