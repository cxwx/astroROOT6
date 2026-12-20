# pil — Parameter Interface Library（M1）

ISDC `.par` 参数接口，所有工具（apps）的参数地基。纯 C，唯一外部依赖 readline。

## 出处（备查链接）

- **本源码 = pil 2.2.1**，取自 INTEGRAL OSA 10.2 官方源码包（ISDC 现役分发地址，2026-12-20 取得）：
  `https://www.astro.unige.ch/integral/download/osa/sw/10.2/osa10.2-source.tar.gz`（69.9MB）
  包内路径 `osa10.2-source/support-sw/pil/`
- 旧地址 `isdc.unige.ch` 已不可达；OSA 现役版本 11.3 只发 Linux 二进制
  （`.../osa/sw/11.3/osa11.3-CentOS_7.9_2009_x86_64.tar.gz` / docker `integralsw/osa`），
  源码在其内部 GitLab（gitlab.renevol.unige.ch，外网不可达）
- 本地原始 tarball 在 `../tmp/dl/osa10.2-source.tar.gz`（tmp 归用户清理；URL 可随时重下）
- 替代库调研结论（HEASOFT param / ESO CPL / IRAF / 自写 shim 均不采用）与
  2.2.1 vs 5.0(2.1) 完整 diff 分析：`../docs/DEPS_ANALYSIS.md` §3.5

## 为什么用 2.2.1 而不是 5.0 捆绑的 2.1

同作者同 API；pil.c 唯一功能差异 = SPR 5023（2012-03-02）：macOS 的 sscanf 把 `"0."`
拆成 `数字`+`'.'`，2.1 误判为非法实数（PIL_BAD_VAL_REAL）——本库目标平台正是 macOS。
其余文件逐字节相同（pil_error.c / pil_sys.c / pil_error.h；pil.h 仅版本串）。

## 相对上游裁掉（不引入）

`pil_f90_api.f90` / `pil_f90_bind.c` / `pil_f90_unix.f90`（Fortran 绑定）、
`cvector.c` / `ISDCcopy.c`（示例程序）、`pilcdemo.c` / `pil_lint.c` / `pil_gen_c_code.c`、
`pil_tools/`（ISDC 构建工具）、doc/、makeisdc1.in（ISDC 构建体系）——均留在参考档案。

## 本目录文件

pil.c / pil.h / pil_error.c / pil_error.h / pil_sys.c / ChangeLog / VERSION（库源码，原样未改动）
（M1 冒烟程序已移 `tests/smoke_pil.c` + `tests/smoke_pil.par`——与上游无关的测试统一进 tests/；
运行统一走 `ctest --test-dir tmp/build --output-on-failure`）

## 冒烟验证（2026-12-20 通过，详细记 docs/PORT_EVAL.md §2）

- 默认值 / 命令行覆盖 / SPR 5023（`scale=0.` 接受）/ EOF(-3004 干净报错) / 非法值拒绝重问
- 实测坑：.par 行必须 7 字段（不足=行被弃-3019，超出=访问即-3001）；f 型参数必须用
  PILGetFname，配错 Get 函数 = BAD_ARG(-3001)；q 模式批处理喂换行=取默认

## 编译配置（对着源码核实的最小宏集）

- `HAVE_READLINE_LIBS`：启用 readline 交互提示（PUBLIC 传给消费者，pil.h 也用它守卫声明）；
  readline 用 Homebrew（8.3，`/opt/homebrew/opt/readline`）
- 不定义 `HAVE_MALLOC_H`（malloc.h 块已整段注释）；`__APPLE__` 分支源码自带；
  `flock_t` 自动 typedef；WIN32 / STARTUP_PIL_* 走默认分支
- 文件锁用 fcntl(F_SETLKW)，macOS 原生支持
