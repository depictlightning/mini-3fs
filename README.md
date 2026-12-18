# Mini-3FS

用一天追踪一次跨块读取，从文件偏移一路走到存储副本，再讨论哪些机制适合大模型 KV Cache。这是独立的 C++ 教学项目，已提供第一讲和可编译的拆分练习。

从[第一讲与运行说明](docs/read-path.md)开始。只需补全 [split_read](labs/split.hpp)，再运行[九项检查](tests/split.cpp)。当前实验在内存中模拟乱序完成，暂未启动网络节点。

## HTML 交互讲义

下载 [CRAQ 交互演示](html/craq.html) 后用浏览器直接打开。所有交互讲义都放在 [html/](html/) 目录，支持离线使用。

先在写入到达 B 时读 B，再让链尾 C 提交，赶在确认返回 B 之前再读一次 B。观察 B 的本地状态有没有变化，以及两次读取为什么能得到不同版本。下方并排展示经典 CRAQ 和 3FS 普通读在同一时刻的处理方式。

## 第一个实验 · 从 3 MiB 处读 6 MiB

假设文件长度为 12 MiB，Chunk 大小为 4 MiB，文件已经分配到两条复制链。教学例子固定链的顺序为 X、Y，循环放置。每条链有三个副本。

| 文件区间（MiB，左闭右开） | Chunk | 所属链 | 本次读取的块内区间（MiB） |
| --- | --- | --- | --- |
| [0, 4) | 0 | X | [3, 4) |
| [4, 8) | 1 | Y | [0, 4) |
| [8, 12) | 2 | X | [0, 1) |

请求覆盖 [3, 9)，拆成 1 + 4 + 1 MiB。这里有三个逻辑片段、两条复制链。正常读路径每段只需从一个可读副本取回，三个副本不意味着三倍读流量。即使中间的 4 MiB 最先到达，也要写到结果缓冲区偏移 1 MiB 处。

第一项练习是用 C++ 实现拆分。用三个边界检查理解结果：长度为零时不发请求，刚好读到块末尾时不多发请求，跨块时各片段的长度之和等于有效读取长度。后续再加入副本选择、写入传播和故障注入。

## 源码阅读顺序

1. [3FS 数据布局](https://github.com/deepseek-ai/3FS/blob/main/docs/design_notes.md)和[链分配测试](https://github.com/deepseek-ai/3FS/blob/main/tests/meta/components/TestChainAllocator.cc)。真实系统给文件选取一段链表项并按种子打乱顺序。例子里的 X、Y 表示已选好的顺序。
2. [miniGFS 教学代码](https://github.com/sfelixwu/miniGFS_reference)。观察客户端、元数据服务和副本如何分工。它采用 GFS 的教学模型。
3. [go-craq 节点测试](https://github.com/despreston/go-craq/blob/HEAD/node/node_test.go)。比较 TestWriteRead、TestReadDirty 和 TestNewTailCommitDirty，再对照 [3FS 故障注入](https://github.com/deepseek-ai/3FS/blob/main/tests/storage/client/TestFaultInjection.cc)。
4. [3FS Cache 设计目标](https://github.com/TrafalgarRicardoLu/3fs-cache/blob/HEAD/docs/superpowers/specs/2026-07-26-3fs-cache-project-design.md)。讨论文件丢失后从持久源回填与 KV 丢失后重新计算的成本差异。
