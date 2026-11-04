# 动态模式 1 最小测试

此目录属于当前 rootfs，新增一个主 ELF 和一个测试共享库 `libdasics-probe.so`。主程序通过当前 LibDASICS 的 `nginx-mode1` 配置构建，固定链接到 0x1000000，入口 `_check_dasics`，解释器 `/lib/ld-linux-riscv64-lp64d.so.1`。复用旧 glibc 和 OpenSSL 两库；不生成 initramfs 或固件。

顶层 `scr/dasics_validation/nginx_build.py` 添加 `--with-dynamic-tests` 即可构建并安装到
`/dasics/dynamic`。默认 Nginx 镜像不包含本测试。它与 Nginx 共用模式 1 运行库及
镜像中的 loader/libc/OpenSSL；不生成独立测试包或测试镜像。

普通检查使用 `run_ordinary.py --qemu <qemu-riscv64> --sysroot <固定工具链/sysroot> --tests <输出/dynamic-tests> --libraries <输出/apps/lib> --report <结果.json>`。它只运行普通模式，不伪造 DASICS auxv。

| case | 普通模式预期 | 保护模式预期 |
| --- | --- | --- |
| normal | 构造函数已运行，跨库加法 42 | 相同 |
| callback | 库回调主程序得到 12 | 保持旧回调/取指恢复结果 |
| trusted-service | 库调用可信 libc strlen 得到 8 | 单份 libc 经旧可信服务路径返回 8 |
| read | 读主程序私有字得到 0x1234 | 无旧软件授权可换入时，旧 load handler 跳过指令，保留 0x55；观察到 fault |
| write | 主程序私有字变为 0x5678 | 旧 store handler 跳过指令，仍为 0x1234；观察到 fault |
| jump | 间接跳转得到 25 | 按旧宽松恢复继续，不改成必须拒绝 |
| syscall | getpid 返回本进程 PID | 观察 ECALL check 后仍代理调用，即使回调返回非零；复现旧语义 |
| fork | 子进程跨库调用/回调成功，父进程 wait 成功 | 同样结果；检查当前内核状态复制与旧进程局部状态 |
| signal | SIGUSR1 handler 执行，随后跨库调用正常 | 同样结果，检查保护上下文恢复 |
| exec | exec 自身后重新运行 normal | exec 尾部传 -dasics，重新进入旧 stage1/stage2 |

每个用例独立进程，最终打印 `RESULT ... status=PASS/FAIL`。保护用例使用 `dasics-dynamic <case> --expect-dasics -dasics`，必须有保护 auxv 才执行；保护用例需在配套 DASICS 硬件与 Linux 上运行。观察器只计数并转交旧处理器，不改变异常决策。exit/finalizer 的旧行为没有借测试修补。

普通结果不能证明保护生效。QEMU auxv 中的 51/55–60 缺失也不能替代候选 Linux 的 auxv 验证；这里只验证旧 glibc 的默认信号栈查询路径可用。
