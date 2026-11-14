# 构建来源和校验

## 独立调用程序

NDK r27d Clang 18.0.4，目标 `aarch64-linux-android26`，C++17。C++ 标准库静态链接，ELF 使用 Android 的 `/system/bin/linker64` 及 libc、libdl、libm。加载段按 16 KiB 对齐。

从仓库根目录执行。Linux 或 macOS 请选择与你的主机匹配的 NDK 工具链目录。

```sh
NDK_BIN="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
"$NDK_BIN/clang++" --target=aarch64-linux-android26 -std=c++17 \
  -O2 -Wall -Wextra -Wpedantic -Werror -static-libstdc++ \
  -Wl,-z,max-page-size=16384 -I include examples/enkernel_demo_v3.cpp \
  -o enkernel_demo_v3.elf
"$NDK_BIN/llvm-strip" --strip-debug enkernel_demo_v3.elf
```

Windows PowerShell 下，先将路径改为实际的 NDK 安装目录。

```powershell
$ndkBin = 'C:\Android\ndk-r27d\toolchains\llvm\prebuilt\windows-x86_64\bin'
& "$ndkBin\clang++.exe" --target=aarch64-linux-android26 -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -static-libstdc++ '-Wl,-z,max-page-size=16384' -I include examples/enkernel_demo_v3.cpp -o enkernel_demo_v3.elf
& "$ndkBin\llvm-strip.exe" --strip-debug enkernel_demo_v3.elf
```

工具链版本和源文件路径可能影响输出字节。文末的 SHA-256 对应 Release 上传的实例。

### 调用程序退出码

| 值 | 含义 |
| --- | --- |
| 0 | 操作通过或显示帮助 |
| 2 | 参数错误 |
| 3 | 驱动连接或目标初始化失败 |
| 4 | 模块定位失败 |
| 5 | 地址检查或读内存失败 |
| 6 | 自测数据与预期不符 |

## 驱动压缩包

使用 NDK r27d、API 26 和 C++20 编译仓库的 `dfm_loader`。输入源码是 `sdk/src/driver.cpp`、`sdk/src/loader.cpp` 和 `sdk/tools/dfm_loader.cpp`。加载器根据 `uname -r` 匹配模块文件名，也接受 `--module` 指定路径。

六个 `.ko` 由上游 GitHub Actions 编译。Windows 侧核验了模块的 AArch64 ELF 类型、模块名和 SHA-256，包中的模块与上游同提交分发包的文件一致。 [上游构建工作流](https://github.com/enenH/enkernel/blob/b443a7d960e8256d7e101dd5760bba564df6036d/.github/workflows/build-kernel.yml) · [CI 记录](https://github.com/enenH/enkernel/actions/runs/43346868036) · [上游发布](https://github.com/enenH/enkernel/releases/tag/2026-11-13-014516-43346868036-1)

| 内核族 | 文件名 |
| --- | --- |
| Android 12 / 5.10 | `dfm-android12-5.10.ko` |
| Android 13 / 5.15 | `dfm-android13-5.15.ko` |
| Android 14 / 6.1 | `dfm-android14-6.1.ko` |
| Android 15 / 6.6 | `dfm-android15-6.6.ko` |
| Android 16 / 6.12 | `dfm-android16-6.12.ko` |
| Android 17 / 6.18 | `dfm-android17-6.18.ko` |

构建矩阵覆盖上述内核族。实机加载仍取决于具体 KMI、内核符号及模块加载策略。

## 发布文件 SHA-256

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| `enkernel-driver-b443a7d.tar.gz` | 732510 | `5e42cceccfcb28764f5570d4463784c6c8297ebae2f2f214cff450c15978e0f3` |
| `enkernel_demo_v3.elf` | 447912 | `a8a804371778366dc103bfa238cb7d61755a8d8bb824ec7a14fa4e4874eb154d` |

Windows 可用 `Get-FileHash -Algorithm SHA256 <文件名>`。Linux 或 Android 上有相应工具时，可用 `sha256sum <文件名>`。进入解压后的驱动包目录，运行 `sha256sum -c SHA256SUMS` 可核对包内加载器和内核模块。
