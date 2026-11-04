# Nginx / ApacheBench 工作负载

本目录构建和打包 Nginx、ab、haveged 及运行依赖。Nginx 源码位于
`apps/nginx` 官方 Git 子模块，父仓库保存原版指针和适配补丁；不导入完整 Nginx 源码。
普通基线和保护版本共用一棵源码，分别动态/静态链接 PCRE、zlib，沿用旧实验选择。
`nginx-openssl` 使用模式 1：单份可信 libc、OpenSSL 合并隔离域和 umaincall。

## 输入

初始化源码：在 rootfs 仓库执行 `git submodule update --init apps/nginx`。
官方仓库为 `https://github.com/nginx/nginx.git`，固定原版提交
`e06bdbd4a20912c5223d7c6c6e2b3f0d6086c928`（nginx 1.27.1）。
`patches/nginx-mode1.patch` 是该原版到已验证适配提交
`1eed097edb329a7bb89ab723bca27db0951e88fc` 的完整差异：20 个文件，+227/-39。
没有追加源码修改，也没有替换为 playground 历史补丁；后者不是当前构建输入。
适配提交仅用于来源追溯，获取源码不需要它或任何自定义 Nginx 分支。

`source.lock.json` 固定原版提交、补丁 SHA-256 和适配来源。
`prepare_source.py` 检查原版检出及补丁摘要，每次删除对应的输出工作目录，
从原版提交复制源码，再在副本上应用补丁。两种构建各自使用
`work/nginx-no-dasics`、`work/nginx-openssl`；不会修改子模块或重复叠加补丁。
最终 `<output>/result.json` 统一记录原版提交、补丁摘要和 rootfs 等软件提交。
`install.py` 将 Nginx、ab、haveged 和可选动态测试安装到一个应用目录，递归收集
共享库并检查 RISC-V ELF 与解释器；loader/libc/OpenSSL 各安装一份。
该目录直接加入现有 initramfs，不生成独立 overlay 归档、阶段清单或包间比较。

其他旧材料单独归档，不提交第三方大源码和动态库二进制。材料版本见
`materials.lock.json`：PCRE、zlib、APR、APR-util、Expat、haveged 源码、ab.c、
已验证的 OpenSSL 安装树。不含 Nginx，也不含工具链。把该归档与项目实验材料
一起分发后，用顶层构建入口的 `--materials` 指定它。

仅在维护材料包时，从**独立副本**导出（禁止在原始交接目录运行）：

```sh
python3 apps/nginx-workload/materials.py export \
  --inputs /path/to/independent-inputs \
  --legacy-openssl /path/to/verified-openssl-prefix \
  --output /path/to/new-materials
```

工具链使用旧 iccd-2025：glibc 源码提交
`a40d55c6c10061e718e29548eab0fbc04313f08b`，工具链仓库提交
`133306dbab4c848d1a561148b18d9480f2dd3442`。
源码、提交、构建配置与已安装二进制已追溯；没有重新构建 glibc。
OpenSSL 和 glibc 保持原产物，不在此流程中更新或重建。

## 构建与运行

从 LinkNan-NG 顶层使用 `scr/dasics_validation/nginx_build.py`，完整命令见
顶层 `docs/dasics-integration/nginx.md`。所有 configure/make 都在新输出目录
执行；rootfs 原有启动入口、内核测试与静态 DASICS 回归保留。

板上命令：

```sh
nginx-workload prepare
nginx-workload protected >/tmp/nginx.log 2>&1 &
nginx_pid=$!
# 等待 /tmp/nginx.log 完成初始化，再执行：
nginx-workload ab 20 1
kill "$nginx_pid"
wait "$nginx_pid"
```

`protected` 展开为 `nginx-openssl -e stderr -c /etc/nginx/nginx.conf -dasics`；
`origin` 使用同一个 ELF 但不传 `-dasics`，`baseline` 使用无运行库的基线 ELF。
默认配置为单进程前台运行、localhost HTTP/HTTPS、gzip 与 `/old/` rewrite。
证书在打包时生成，仅用于本地实验；不提交私钥。

普通 QEMU 检查验证 HTTP/HTTPS 正文、gzip、rewrite 和 ab；不代表 DASICS
硬件隔离测试。板测必须使用匹配硬件的 Linux/LibDASICS 与 Sv39/no4lvl。

`install.py` 同时安装 `/usr/bin/nginx-test origin|protected`，供顶层统一串口测试
调用：检查静态正文和 HTTPS，保护模式执行一分钟 ab。复用 `nginx-workload`
启动参数，不改变库隔离策略。每次日志保留在板上 `/tmp/nginx-test.*`。
