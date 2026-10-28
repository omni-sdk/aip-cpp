# AIP-CPP

[AIP](https://gitee.com/omni-kit/aip) (Agent Interaction Protocol) 的 C++17 实现，与 Go 版引擎和指令行为对齐。

## 与 Go 版对齐情况

| 维度 | 状态 |
|------|------|
| 协议解析（指令头、id/sentry 校验、`cmd#id?` 查询、命名空间） | 已对齐 |
| 结果结构（cmd/id/code/text/data、truncated/read/total、Simplex） | 已对齐 |
| 序列化（key:value、多行哨兵、omitempty） | 已对齐 |
| 出口截断（UTF-8 安全截断） | 已对齐 |
| 状态监听（Monitor）、过滤器（Filter）、指令提取（ExtractCommands） | 已对齐 |
| 路径解析（workspace 基准、绝对路径、越界保护） | 已对齐 |
| 编码（UTF-8/UTF-16/UTF-16LE/BE/GBK/GB2312/GB18030/Big5） | 已对齐（Windows 代码页实现） |
| 文件指令（make/read/write/delete/append/copy/move/rename/list/tree/stat/find/replace/insert） | 已对齐 |
| 压缩（zip/unzip，支持 zip 与 tar） | 自实现，store 模式 |
| 执行（execute / terminal 双实现，超时、异步、日志、进程树终止） | 已对齐 |
| fetch（8 种提取模式、断点续传下载、代理、自定义头） | 已对齐（WinHTTP） |
| doc / task / daemon / when / run / regex / length / pipe | 已对齐 |
| say / version / help | 已对齐 |
| config / workspace 指令 | 按需求不实现 |

## 指令清单（38 条）

**文件系统**：make read write delete copy move rename list tree stat find replace insert zip unzip

**系统执行**：execute terminal daemon uname chmod chown power

**网络**：fetch ftp ssh

**数据处理**：pipe regex length when run

**管理**：doc（别名 knowledge） task

**协议**：say version help

## 目录结构

```
aip-cpp/
├── src/
│   ├── engine/       核心引擎
│   │   ├── common / inspect / register / params / result
│   │   ├── executor / global / monitor / filter / extract
│   │   ├── marshal / truncate / workspace / encoding
│   ├── commands/     38 条指令实现
│   ├── configure/    YAML 配置
│   ├── logger/       按小时切割日志
│   ├── cmd/          aip.cpp（CLI 入口）
│   └── server/       aip_ws.cpp（WebSocket 服务）
├── config/app.yaml
├── test/
│   ├── test_suite.cpp   128 项多维度测试
│   └── build_test.bat
├── build_aip.bat
├── build_ws.bat
├── compile.bat
└── CMakeLists.txt
```

## 编译

```bash
# CLI 工具
build_aip.bat

# WebSocket 服务
build_ws.bat

# 测试套件
cd test && build_test.bat
```

依赖：MinGW-w64 g++ 16+（或 MSVC 2019+），Windows 链接 `winhttp`、`ws2_32`。

## 测试

```bash
cd test
build_test.bat
test_suite.exe
```

覆盖 9 大类共 128 项：

| 类别 | 项数 | 说明 |
|------|------|------|
| A 协议解析层 | 15 | 指令头、id/sentry 校验、查询语法、命名空间、白名单、提取、单工 |
| B 编码层 | 9 | 7 种编码写入再读回、UTF-16 BOM、不支持编码报错 |
| C 文件指令 | 49 | make/read/write/append/insert/replace/copy/move/rename/list/tree/stat/find/zip/unzip/delete |
| D 文本处理 | 10 | pipe/regex/length/when（含 && || != ==*）/run |
| E 执行指令 | 10 | execute/terminal 正常、非零退出、超时、异步、无效目录 |
| F 系统与管理 | 20 | uname/version/help/power/daemon/doc/task/chmod |
| G 序列化与截断 | 6 | 单行/多行/空 cmd、超限截断、UTF-8 安全 |
| H 配置与路径 | 8 | workspace 绝对路径、越界保护、workdir 解析、配置读取 |
| I 回归用例 | 9 | mode/on_error 组合、非指令行、空输入、全指令注册、config/workspace 不注册 |

当前结果：**128 / 128 通过，通过率 100%**。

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

状态码：`20` 成功、`21` 截断、`40` 客户端错误、`41` 指令未找到、`42` 资源不存在、`45` 白名单拦截、`50` 超时、`52` 外部程序失败。

## 许可证

MIT License

## 仓库

https://gitee.com/omni-kit/aip-cpp.git