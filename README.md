# LEP-CPP

[LEP](https://gitee.com/omni-kit/lep) (Language Execution Protocol) 的 C++17 实现，与 Go 版引擎、指令行为、服务层对齐。

## 与 Go 版对齐情况

| 维度 | 状态 |
|------|------|
| 协议解析（指令头、id/sentry 校验、`cmd#id?` 查询、命名空间） | 已对齐 |
| 结果结构（cmd/id/code/text/data、truncated/read/total、Simplex） | 已对齐 |
| 序列化（key:value、多行哨兵、omitempty） | 已对齐 |
| 出口截断（UTF-8 安全截断） | 已对齐 |
| 状态监听（Monitor）、过滤器（Filter）、指令提取（ExtractCommands） | 已对齐 |
| 路径解析（workspace 基准、绝对路径、越界保护、workdir 解析） | 已对齐 |
| 编码（UTF-8/UTF-16/UTF-16LE/BE/GBK/GB2312/GB18030/Big5） | 已对齐（Windows 代码页实现） |
| read 的 `lines` 行号参数（v3.0.1） | 已对齐 |
| 文件指令（make/read/write/delete/append/copy/move/rename/list/tree/stat/find/replace/insert） | 已对齐 |
| 压缩（zip/unzip，支持 zip 与 tar，store 模式） | 自实现，无外部依赖 |
| 执行（execute / terminal 双实现，超时、异步、日志、进程树终止） | 已对齐 |
| 执行目录参数（execute / terminal / daemon 统一为 `cwd`） | 已对齐 |
| fetch（8 种提取模式、断点续传下载、代理、自定义头） | 已对齐（WinHTTP） |
| FTP（真实协议客户端，PASV 数据连接，list/nlst/cwd/pwd/cdup/retr/stor/dele/rename） | 已对齐 |
| SSH（会话式，cmd/get/put/rm/rename，通过外部 ssh/scp） | 已对齐 |
| doc / task / daemon / when / run / regex / length / pipe | 已对齐 |
| say / version / help | 已对齐 |
| config / workspace 指令 | 按需求不实现 |
| WebSocket 服务（/ws、/api/list、/api/send、/api/execute、status 广播、心跳可关闭） | 已对齐 |

## 指令清单（36 条）

**文件系统**：make read write delete copy move rename list tree stat find replace insert zip unzip

**系统执行**：execute terminal daemon uname chmod chown power

**网络**：fetch ftp ssh

**数据处理**：pipe regex length when run

**管理**：doc（别名 knowledge） task

**协议**：say version help

## 目录结构

```
lep-cpp/
├── src/
│   ├── engine/       核心引擎（14 个模块）
│   │   ├── common / inspect / register / params / result
│   │   ├── executor / global / monitor / filter / extract
│   │   ├── marshal / truncate / workspace / encoding
│   ├── commands/     36 条指令实现
│   ├── configure/    YAML 配置
│   ├── logger/       按小时切割日志
│   ├── cmd/          lep.cpp（CLI 入口）
│   └── server/       lep_ws.cpp（WebSocket 服务）
│       ├── ws_proto / ws_json / ws_pool
│       ├── ws_handler（含 StatusBroadcaster）
│       ├── ws_api（list / send / execute）
│       └── sha1 / base64
├── config/app.yaml
├── test/
│   ├── test_suite.cpp        128 项多维度测试
│   ├── build_test.bat
│   ├── test_ws_client.py     17 项 WebSocket 测试
│   └── cmd_*.lep             指令样例文件
├── build_lep.bat
├── build_ws.bat
├── compile.bat
└── CMakeLists.txt
```

## 编译

```bash
# CLI 工具
build_lep.bat

# WebSocket 服务
build_ws.bat

# 测试套件
cd test && build_test.bat
```

依赖：MinGW-w64 g++ 16+（或 MSVC 2019+），Windows 链接 `winhttp`、`ws2_32`。

## 测试

### 主测试套件（128 项）

```bash
cd test
build_test.bat
test_suite.exe
```

| 类别 | 项数 | 说明 |
|------|------|------|
| A 协议解析层 | 15 | 指令头、id/sentry 校验、查询语法、命名空间、白名单、提取、单工 |
| B 编码层 | 9 | 7 种编码写入再读回、UTF-16 BOM、不支持编码报错 |
| C 文件指令 | 49 | make/read/write/append/insert/replace/copy/move/rename/list/tree/stat/find/zip/unzip/delete |
| D 文本处理 | 10 | pipe/regex/length/when（含 && \|\| != ==*）/run |
| E 执行指令 | 10 | execute/terminal 正常、非零退出、超时、异步、无效目录 |
| F 系统与管理 | 20 | uname/version/help/power/daemon/doc/task/chmod |
| G 序列化与截断 | 6 | 单行/多行/空 cmd、超限截断、UTF-8 安全 |
| H 配置与路径 | 8 | workspace 绝对路径、越界保护、workdir 解析、配置读取 |
| I 回归用例 | 9 | mode/on_error 组合、非指令行、空输入、全指令注册、config/workspace 不注册 |

**结果：128 / 128 通过，通过率 100%**

### WebSocket 测试（17 项）

```bash
# 先启动服务
lep_ws.exe --addr 127.0.0.1:9700

# 再运行客户端测试
D:\env\Python310\python.exe test\test_ws_client.py
```

| 类别 | 项数 | 说明 |
|------|------|------|
| WS 握手 | 3 | 101 响应、Sec-WebSocket-Accept、子协议回显 |
| WS 指令执行 | 3 | 单条、多条、查询语法 |
| WS 状态广播 | 1 | status 事件推送到其他连接 |
| WS 错误处理 | 2 | 未注册指令返回 41、非指令文本静默 |
| /api/list | 2 | 200 响应、code=20 |
| /api/execute | 2 | 执行成功、空内容提示 |
| /api/send | 4 | 目标注册、200 响应、消息送达、目标不存在返回 42 |

**结果：17 / 17 通过，通过率 100%**

## WebSocket 服务

### 接口

| 接口 | 方法 | 说明 |
|------|------|------|
| `/ws` | WebSocket | 指令通道，支持 `Sec-WebSocket-Protocol` 作为连接 ID |
| `/api/list` | GET | 列出当前带 ID 的连接 |
| `/api/send` | POST | 向指定连接发送消息，body: `{"target":"id","text":"..."}` |
| `/api/execute` | POST | 执行 LEP 指令，body: `{"content":"..."}`，返回 `{"content":"..."}` |

### WebSocket 消息

客户端发送：
```json
{"type":"text","text":"uname#id01:"}
```

服务端返回：
```json
{"type":"exec_result","text":"cmd:uname\nid:id01\ncode:20\ntext:success\ndata:..."}
```

状态广播（其他连接可见）：
```json
{"type":"status","id":"id01","status":"running"}
```

### 心跳

`config/app.yaml` 中 `heartbeat: 0` 表示关闭心跳。大于 0 时，距上次通信超过该秒数发送：
```
id:heartbeat
code:00
data:2026/10/31 19:38:33
```

## 指令格式

```
command#id:主参数
param:单行参数
param@sentry:
多行参数
sentry
```

查询指令说明：`command#id?`

返回格式：

```
cmd:指令名
id:事务编号
code:状态码
text:提示文本
data:结果
```

状态码：

| 码 | 含义 |
|---|---|
| 20 | 成功 |
| 21 | 成功但内容被截断 |
| 40 | 客户端错误 |
| 41 | 指令未找到 |
| 42 | 资源不存在 |
| 45 | 白名单拦截 |
| 50 | 超时 |
| 52 | 外部程序失败 |
| 55 | 网络底层故障 |

## 与 Go 版的已知差异

| 项 | 说明 |
|---|---|
| zip 压缩方法 | 仅 store（不压缩），不支持 deflate；`format:tar.gz`、`tar.bz2` 返回明确不支持提示 |
| unzip | 仅解 store 方法的 zip，遇 deflate 返回明确错误 |
| 编码 | 基于 Win32 代码页实现，非 Windows 平台返回不支持 |
| 命令调度层 | 无 Go 版 `ws.exe` 的 SQLite 持久队列与热部署，lep_ws 直接内置引擎执行 |
| ssh | 通过外部 ssh/scp 命令完成，不内置 SSH 协议栈 |

## 仓库

https://gitee.com/omni-kit/lep-cpp.git

---

## 作者

| 项目 | 信息 |
|------|------|
| 作者 | Shi XIngyue |
| Gitee | [omni-kit](https://gitee.com/omni-kit) |
| AtomGit | [omni-kit](https://atomgit.com/omni-kit) |
| 邮箱 | joe_sen@yeah.net |
| 许可证 | MIT License |

## 许可证

MIT License - 详见 [LICENSE](./LICENSE)

Copyright (c) 2026 Shi XIngyue