# 第一讲 · 从文件中间读 6 MiB，要访问几台机器？

把一个文件看成连续的字节数组，是文件系统给应用提供的便利。应用只指定文件、起点和长度。到了存储端，某块 SSD 可能只保存了其中几个片段。连接这两种视角的工作，主要发生在客户端。

## 先看一次请求会经过谁

假设推理进程已经打开一个 12 MiB 的文件，想从偏移 3 MiB 读出 6 MiB。图中省略权限检查和失败重试，箭头表示信息流。

~~~text
元数据服务 ── 文件标识、长度、布局 ──┐
                                    ├── 客户端 ── 读 Chunk 0 ── 链 X 中的一个目标
集群管理服务 ── 路由、链成员和版本 ──┘         ├── 读 Chunk 1 ── 链 Y 中的一个目标
                                              └── 读 Chunk 2 ── 链 X 中的一个目标
~~~

元数据服务负责回答“这是哪个文件、怎样切分”。管理服务维护“这条链当前有哪些存储目标”。客户端拿到布局和路由后，可以向存储服务直接请求数据。文件的 6 MiB 内容无需经元数据服务转发。客户端能复用已有信息，图中左侧的箭头不代表每次读取都要重新发两个 RPC。

**分片决定要读哪些字节，复制决定同一批字节有哪些可选来源。** 存储目标是逻辑单位，一台机器可以承载多个目标。因此只知道分片数和副本数，无法确定会访问几台物理机。

## 手算一遍寻址

为方便观察，先把 MiB 缩成字节。每块 4 字节，读区间 [3, 9)，末端 9 不在范围内。

~~~text
文件偏移   0 1 2 3 | 4 5 6 7 | 8 9 10 11
内容       A B C D | E F G H | I J  K  L
本次需要         D | E F G H | I
结果偏移         0   1 2 3 4   5
~~~

文件中的 E 在偏移 4，位于第 1 块的偏移 0，读出来应放在结果缓冲区的偏移 1。这三个数字分别属于文件、块和请求。把它们混在一起，程序可能每次都读对字节，却返回顺序错误的结果。

| 文件位置 p | 块号 | 块内偏移 | 本段长度 | 结果偏移 | 链 |
|---:|---:|---:|---:|---:|---|
| 3 | 0 | 3 | 1 | 0 | X |
| 4 | 1 | 0 | 4 | 1 | Y |
| 8 | 2 | 0 | 1 | 5 | X |

先做整数除法和取余得到块号与块内偏移。每次最多读到当前块末尾，同时不能超过请求剩余长度或文件末尾。结果偏移等于 p 减去请求起点。若最后一个片段先完成，直接把 I 放到下标 5，前面五个位置留给 D 和 EFGH。

若 X 选择机器 A、Y 选择机器 B，两次 X 都走 A，这次会读两台机器。如果第二次 X 换了机器 C，就会读三台。是否合并请求，还取决于客户端批处理。**逻辑片段数、网络请求数、磁盘 I/O 次数要分别统计。**

## 对照真实 3FS

本讲以官方提交 [e23f2af](https://github.com/deepseek-ai/3FS/tree/e23f2af4a0c39a4270888737a35a7327a5e59a5d) 为准。第一次阅读只跟踪以下变量。

1. [PioV::chunkIo](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/src/fuse/PioV.cc#L98-L139) 按边界拆分。跟踪 opOff、chunkOff 和 chunkLen。若单次操作有额外限制，内部循环还会继续切小。随后 executeRead 调用 batchRead。
2. [File::getChunkId 和 getChainId](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/src/fbs/meta/Schema.cc#L62-L90) 分别解决身份和位置。两个文件都可以有第 0 块，因此存储端还需要文件标识。本实验只处理一个文件。
3. [Layout::getChainOfChunk](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/src/fbs/meta/Schema.cc#L192-L197) 用块索引对条带宽度取余，得到文件链列表中的槽位。这里演示普通 track 0，假设链列表已排好为 [X,Y]。余数 0 并不代表物理机器 0。

## 沿同一条链看一次写入

配套 [CRAQ 交互讲义](../html/craq.html) 可以离线打开。重点观察链尾已经提交、确认还在途中的那一步。

设 X 的成员为 A、B、C。客户端更新 Chunk 0，数据沿 A → B → C 传播。C 提交后，确认沿 C → B → A 返回。每个前驱收到确认再提交本地更新。先只看一个 Chunk，不能由此推出一次跨块写具有事务原子性。

考虑 C 已提交 v2，B 尚未收到确认的时刻。读 C 已经能得到 v2。若稍后读 B 却直接返回旧的 v1，就会观察到版本倒退。B 也不能随意提前返回 v2，因为在另一个时序中 C 可能还没收到这次写。

这正是读副本要检查版本的原因。[官方协议说明](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/docs/design_notes.md#L151-L173) 区分了经典 CRAQ 查询链尾和 3FS 的处理。看 [ChunkReplica.cc](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/src/storage/store/ChunkReplica.cc#L55-L66)，在这条普通读路径上，已提交版本和更新版本不一致时返回 kChunkNotCommit，客户端可重试。允许读取未提交数据是另一种显式选择。写侧从 [StorageOperator.cc](https://github.com/deepseek-ai/3FS/blob/e23f2af4a0c39a4270888737a35a7327a5e59a5d/src/storage/service/StorageOperator.cc#L443-L486) 跟踪转发和版本校验。

## 今天的动手部分

只改 [labs/split.hpp](../labs/split.hpp) 中的 split_read。返回按文件位置递增的 Piece 列表，四个字段依次是块号、块内偏移、长度、结果偏移。输入输出均以字节计。函数已处理非法块大小、空请求和起点越界。注意无符号加法可能回绕，先用 file_size - start 限制可读长度。

在仓库根目录执行，Windows PowerShell 使用下列两行。

~~~powershell
g++ -std=c++17 -Wall -Wextra tests/split.cpp -o split-test.exe
.\split-test.exe
~~~

Linux 下使用同一条编译命令，执行 ./split-test.exe。初始版本通过前三项后提示 TODO 并以非零状态退出。完成后应看到 9 checks passed。[测试](../tests/split.cpp) 最后一项刻意反过来完成请求，检查拼出来的字符串是否仍然是 DEFGHI。

## 回到 KV Cache

假设存储后端把多个 KV Block 打包在一个文件里。推理引擎知道某段前缀命中了哪些 Block，索引给出它们对应的文件区间。本节的拆分逻辑把区间转换成存储请求。KV Block 由推理引擎定义，Chunk 由文件布局定义，边界可以不对齐。

即使所有字节都正确回填，仍需上层确认模型版本、前缀和张量布局匹配。文件系统保障的字节正确性和推理引擎要求的复用正确性，是两项独立的检查。
