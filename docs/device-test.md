# 手机实机测试记录

以下是手机终端的测试输出。日志从已可用的 DFM 接口开始，验证范围为自身进程读取。

## v2 缓存路径对照

```text
[OK] DFM connection: fd=3
[OK] Module: pid=21675 name=enkernel_demo_v2.elf base=0x0000005d9e088000 span=0x55000
[OK] Read 32 bytes at 0x0000005d9e088000
  0x0000005d9e088000  7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00  |.ELF............|
  0x0000005d9e088010  03 00 b7 00 01 00 00 00 60 cc 01 00 00 00 00 00  |........`.......|
[OK] ELF magic at the requested address
[OK] Local marker at 0x0000007fe48c5380: 0x1122334455667788
[WARN] Self marker READ: expected=0x1122334455667788 actual=0x0000000000000000
[OK] Self marker READ_CACHE: expected=0x1122334455667788 actual=0x1122334455667788
[OK] Self-test passed with READ_CACHE
```

程序直接读取和驱动 `READ_CACHE` 在同一栈地址上读到相同的固定值，普通 `READ` 返回零。普通读走非缓存物理映射。`READ_CACHE` 在访问该映射前用 `dc cvac` 和 `dsb sy` 执行缓存维护。这次测试观测到了普通读返回旧数据的现象。 [上游实现](https://github.com/enenH/enkernel/blob/b443a7d960e8256d7e101dd5760bba564df6036d/mem.c#L1191-L1295)

## v3 默认路径复测

```text
[OK] DFM connection: fd=3
[OK] Module: pid=22958 name=enkernel_demo_v3.elf base=0x0000006023f90000 span=0x54000
[OK] Read 32 bytes via READ_CACHE at 0x0000006023f90000
  0x0000006023f90000  7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00  |.ELF............|
  0x0000006023f90010  03 00 b7 00 01 00 00 00 e0 cb 01 00 00 00 00 00  |................|
[OK] ELF magic at the requested address
[OK] Self marker via READ_CACHE at 0x0000007fc16855c0: expected=0x1122334455667788 actual=0x1122334455667788
[OK] Self-test passed with READ_CACHE
```

v3 返回有效 FD、模块基址和映射跨度。默认读取路径返回了正确的 ELF 头和 64 位栈数据。PID 和虚拟地址随启动变化。
