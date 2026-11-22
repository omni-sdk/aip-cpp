# 更新日志

## v1.3.1 — 2026-11-01

### 破坏性变更

- `execute`、`terminal`、`daemon` 三个指令的参数 `at` 更名为 `cwd`
  - 对齐 Go 版 `params.Get("cwd")`
  - `daemon start` 的 `cwd` 改用 `resolveWorkdirPath` 解析，与 execute/terminal 一致
  - 旧参数 `at` 不再识别；`ftp` 的 `cwd` 是 FTP 远程目录，语义不同，不受影响

### 测试

- 主测试套件新增 E1-7：验证 `cwd` 参数生效（在指定目录执行 `cd`，输出应包含该目录）
- E1-6 校验文案改为 `cwd not found`
- 测试用例中的 `at:` 全部改为 `cwd:`

## v1.3.0 — 2026-10-31

与 Go 版 AIP 1.4.6 对齐，补齐服务层。

### 引擎层

- 新增 `engine/inspect`：完整参数解析，sentry 配对与闭合校验、id/sentry 合法性、EndLine 定位
- 新增 `engine/monitor`：12 个状态枚举、StatusListener、resultCodeToState
- 新增 `engine/filter`：CommandFilter，返回空则跳过并返回 code 19
- 新增 `engine/extract`：从任意文本提取指令，哨兵结束行后可继续提取
- 新增 `engine/encoding`：统一编码入口，Windows 代码页实现 7 种编码
- 新增 `engine/metaprovider`：`cmd#id?` 查询依赖的自省接口
- `result`：新增 `cmd`、`simplex` 字段
- `register`：指令头正则改为 `(.*)` 允许主参数含 `#`，sentry 改为 2~32 位，新增 `?` 查询分支
- `executor`：接入预检、查询、过滤器、状态通知、单工跳过
- `marshal`：按 Go 版字段顺序输出，支持 truncated/read/total
- `workspace`：支持绝对路径、越界返回原路径、新增 resolveWorkdirPath、workspaceDir
- `common`：isValidHash 改为 isValidSentry，长度 2~32

### 指令层

- 新增：`say`（单工）、`version`（1.4.6）、`help`
- 重写：`make`/`read`/`write`/`append`/`insert`/`replace`/`pipe`/`regex`（编码支持与 range）
- 重写：`execute`/`terminal`（超时、异步、at、日志、进程树终止，且两者零依赖）
- 重写：`fetch`（8 种提取模式 + 断点续传，WinHTTP）
- 重写：`delete`（回收站 + trash_limit）
- 重写：`find`（通配符转正则）、`when`（完整表达式求值）、`length`、`daemon`
- 重写：`zip`/`unzip`（自实现 zip 与 tar，不再依赖 powershell）
- 重写：`ftp`（真实 FTP 协议客户端，PASV 数据连接）
- 重写：`ssh`（会话式，cmd/get/put/rm/rename，通过外部 ssh/scp）
- 命名对齐：`doc`（保留 `knowledge` 别名）、`power`（保留 `sys_power` 别名）
- `read`：新增 `lines` 行号参数（对齐 Go v3.0.1）
- 移除：`config`、`workspace` 指令（按需求不实现）

### 服务层

- 新增 `/api/execute` 接口：对 content 做 AIP 预检与执行，结果按 output_format 序列化
- 新增状态广播：StatusBroadcaster 实现 StatusListener，实时推送 status 事件到全部连接
- 新增 socket 写锁：避免 status 广播与 /api/send 并发写导致帧交错
- 修复 HTTP 请求读取：按 Content-Length 读取完整 body
- 心跳遵循 `heartbeat` 配置，设为 0 时关闭
- 心跳格式对齐 Go 版：`id:heartbeat\ncode:00\ndata:...`

### 构建

- `build_aip.bat` / `build_ws.bat` / `compile.bat` / `CMakeLists.txt` 全部重写，修正原先引用不存在文件的问题
- 链接 `winhttp`、`ws2_32`
- `config/app.yaml`：键 `knowledge` 改为 `doc`，新增 `trash_limit: 50`，`heartbeat` 设为 0

### 测试

- 新增 `test/test_suite.cpp`：128 项多维度测试，覆盖 9 大类
- 新增 `test/test_ws_client.py`：17 项 WebSocket 与服务接口测试
- 结果：主测试 128/128 通过，WS 测试 17/17 通过

### 修复的真实缺陷

- `fetch_html_parser` 用裸指针指向 vector 元素，扩容即失效 → 改 unique_ptr 构建器树
- `aip.exe` 输出走文本模式，`\n` 被转成 `\r\n` → `_setmode(_O_BINARY)`
- `zip`/`unzip` 内嵌指令 id 只有 1 位，被 id 校验直接拒绝
- `find` 把 `*.txt` 当正则，`std::regex` 不接受
- `when` 完全没解析 `if` 表达式，只看首个结果 code
- `execute` 原实现为单次 popen，无超时、无异步、无进程树终止
- `terminal` 原实现直接委托 execute，违背设计约束
- `ftp` 只登记内存会话，未建立真实 FTP 连接

## v1.2.0 — 2026-08-11

- 新增 `aip_ws` WebSocket 服务基础框架
- 新增 `terminal`、`daemon`、`when`、`run` 指令
- 新增 `fetch` 基础 HTTP 请求

## v1.0.0 — 2026-08-11

- 首个版本，移植 Go 版 AIP 核心引擎与 27 条指令