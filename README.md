# enkernel Android ARM64 对接与实机验证

本仓库整理 [enenH/enkernel](https://github.com/enenH/enkernel) 的 Android ARM64 调用示例、驱动包、分析报告和手机实测记录。驱动 ABI 固定到上游提交 [b443a7d](https://github.com/enenH/enkernel/commit/b443a7d960e8256d7e101dd5760bba564df6036d)。测试版 v3 默认用 DFM 的 `READ_CACHE` 读内存，已在测试手机上验证自身进程读取。

## 下载

在 [v0.1.0 Release](https://github.com/lingxin14520/enkernel-integration/releases/tag/v0.1.0) 分别下载两个文件。请使用有此私有仓库访问权限的 GitHub 账号。

| 文件 | 用途 | 构建来源 |
| --- | --- | --- |
| `enkernel-driver-b443a7d.tar.gz` | 解压后用 `bin/dfm_loader` 加载 `modules/` 里的 `.ko` | 加载器由原仓库源码交叉编译，六个 `.ko` 来自上游 CI |
| `enkernel_demo_v3.elf` | 驱动加载后可单独运行的测试程序 | NDK r27d，Android ARM64、API 26、C++17 |

两个下载文件的 SHA-256、六种内核族和构建命令见[构建与校验](docs/build.md)。

## 在手机上运行

手机需要 root，内核需要允许加载兼容模块。先解压驱动包，保留 `bin/` 和 `modules/` 的相对位置。将解压目录和独立 ELF 放到手机的 `/data/local/tmp/`。从电脑用 ADB 推送的命令如下。

```powershell
tar -xzf enkernel-driver-b443a7d.tar.gz
adb push enkernel-driver-b443a7d /data/local/tmp/
adb push enkernel_demo_v3.elf /data/local/tmp/
```

在手机 root 终端执行：

```sh
cd /data/local/tmp
chmod 755 enkernel-driver-b443a7d/bin/dfm_loader enkernel_demo_v3.elf
uname -r
./enkernel-driver-b443a7d/bin/dfm_loader
./enkernel_demo_v3.elf
```

加载器会按 `uname -r` 匹配内核代际。若已确定对应的内核族，也可用 `--module` 指定解压后的单个 `.ko`。下例适用于 Android 12 / 5.10 内核族。

```sh
./enkernel-driver-b443a7d/bin/dfm_loader --module ./enkernel-driver-b443a7d/modules/dfm-android12-5.10.ko
```

无参数自测会连接驱动，查自身模块基址，读取开头 32 字节并校验 ELF 魔数，再检查刚写入栈上的 64 位固定值。成功时打印 `[OK] Self-test passed with READ_CACHE`。

```sh
./enkernel_demo_v3.elf --status
./enkernel_demo_v3.elf 1234 libc.so
./enkernel_demo_v3.elf 1234 libc.so 0x0 32
```

`--status` 单独检查已有连接。将 `1234` 替换为实际目标 PID。模块名按映射文件名的子串匹配，偏移相对于驱动返回的基址。读取长度 1 至 256 字节，默认 32。映射跨度可能含有间隙，跨入未映射或未驻留页面时仍可能读失败。加载失败时查看 `logcat -s enkernel`，并记录 `uname -r` 与加载器的完整输出。

## 程序接入

将[对接头](include/enkernel_kernel.h)复制到 Android ARM64 C++17 工程。头文件内嵌本版本的 ABI。

```cpp
#include "enkernel_kernel.h"

bool read_module_header(pid_t pid, uint32_t& magic) {
    enkernel::c_driver driver;
    if (!driver.initialize(pid))
        return false;
    const uintptr_t base = driver.get_module_base("libc.so");
    return base != 0 && driver.read(base, magic);
}
```

- 返回 `bool` 的 `read(addr, value)` 和 `read(addr, buf, size)` 能区分读取成功与失败。失败后用 `last_error()` 取正 errno。
- `read()` 和 `read<T>()` 默认走 `MEM_IOC_READ_CACHE`。`read_cache()` 可显式请求同一路径。诊断缓存差异时可用 `read_raw()`，普通读取可能在返回成功时交付旧数据。
- DFM 使用匿名 FD 和 `'D'` 类 ioctl。现有 `601/602` 客户端需要独立适配。DFM 的进程内存写入通过获准的 `system_server` 传感器库会话提供。
- 调用对象持有自己的驱动 FD。多线程共享对象时，调用方应串行操作。UDP、触摸和硬件断点有内核全局状态，多客户端使用时需协调。

## 源码、报告和测试记录

- [完整示例源码](examples/enkernel_demo_v3.cpp)包含无参数自测、连接检查和按 PID 与模块读取。
- [v2 与 v3 实机日志](docs/device-test.md)记录普通读与缓存维护读的差异，以及 v3 的复测结果。
- [源码分析报告 Word](docs/enkernel-source-analysis-b443a7d.docx)覆盖驱动入口、ABI、内存、futex、UDP、硬件断点和风险优先级。报告编写于手机自测之前，后续设备证据见实机日志。
- [构建与校验](docs/build.md)记录 NDK 命令、上游模块来源、退出码和 SHA-256。

已验证范围是日志所示手机上通过已加载 DFM 读取自身进程。设备的 `uname -r`、加载器单独输出和其他 PID 的跨进程读取不在现有日志中。
